// Firmware xe xích robot — ESP32-C3 / ESP32 thường (Bluetooth LE) hoặc ESP32-CAM (Wi-Fi + video) + L298N.
// Giao diện: ui/index.html (đăng trên GitHub Pages), dùng Web Bluetooth của Chrome Android.
// Giao thức (text, ghi vào đặc tính CMD):  "d <trai> <phai>"  mỗi giá trị -100..100 (%), ~20 lần/giây
//                                          "s"                dừng ngay
//                                          "f <0..100>"       đèn flash (chỉ ESP32-CAM)
//                                          "k <1|0>"          khoá cứng / mở khoá động cơ (bật xe lên là khoá)
// Xe → điện thoại (notify đặc tính TEL) mỗi giây: "t <ms_uptime> <trai_duty> <phai_duty> <pin_mV> <rssi_dBm> <den_%> <khoa>"
//   pin_mV = 0 khi chưa lắp mạch đo; rssi = 0 khi chưa đọc được; den = -1 khi bo không có đèn flash.
// ESP32-CAM (make BOARD=cam): không dùng Bluetooth; xe tự phát Wi-Fi, giao diện + video + lệnh qua cam_net.cpp.
#include "config.h"
#include "net.h"
#ifndef XE_BOARD_CAM
#include <BLE.h>
#if __has_include(<host/ble_gap.h>)
#include <host/ble_gap.h>   // đọc RSSI trực tiếp từ NimBLE (ESP32-C3)
#define HAS_NIMBLE_RSSI 1
#else
#include <esp_gap_ble_api.h>   // ESP32 thường (Bluedroid): hỏi RSSI, kết quả về qua sự kiện GAP
volatile int8_t rssiAsync = 0;
#endif
#endif

struct Motor { uint8_t en, a, b; bool inv; int target; int current; };
Motor left  = {PIN_ENA, PIN_IN1, PIN_IN2, INVERT_LEFT,  0, 0};
Motor right = {PIN_ENB, PIN_IN3, PIN_IN4, INVERT_RIGHT, 0, 0};

volatile uint32_t lastCmdMs = 0;
bool failsafeOn = true;       // true = đang dừng vì không có lệnh
volatile int cmdPctL = 0, cmdPctR = 0;   // % điện thoại gửi gần nhất (sau giới hạn pin)
volatile uint32_t cmdCount = 0;          // đếm lệnh để tính lệnh/giây
#ifndef XE_BOARD_CAM
BLEServer bleServer;
BLECharacteristic telChr;
#endif
int batMv = 0;        // điện áp pin đã lọc (mV), 0 = chưa có mạch đo
int8_t rssi = 0;
int flashPct = -1;
volatile bool locked = true;   // khoá cứng: bỏ qua lệnh lái + phanh điện. Bật xe lên là khoá, mở từ điện thoại.    // đèn flash 0..100 %, -1 = bo không có đèn

void setFlash(int pct) {
#ifdef PIN_FLASH
  flashPct = constrain(pct, 0, 100);
  ledcWrite(PIN_FLASH, flashPct * 255 / 100);
#endif
}      // sóng BLE của điện thoại đang nối (dBm)

// Đọc pin: trung bình 16 mẫu, lọc trượt để bỏ dao động khi motor kéo
void readBattery() {
  if (PIN_BAT < 0) { batMv = 0; return; }   // bo không có chân đo pin
  uint32_t sum = 0;
  for (int i = 0; i < 16; i++) sum += analogReadMilliVolts(PIN_BAT);
  float mv = sum / 16.0f * (BAT_R1 + BAT_R2) / BAT_R2 * BAT_CAL;
  if (mv < 5500 || mv > 9500) { batMv = 0; return; }   // ngoài dải 2S: chưa lắp mạch chia áp (chân thả nổi đọc ~4.5 V)
  batMv = batMv ? (int)(batMv * 0.8f + mv * 0.2f) : (int)mv;
}
bool batCritical() { return batMv && batMv < BAT_CRIT_MV; }

// Log ra Serial (115200): mốc thời gian + nội dung. Xem bằng `make monitor`.
// Log 2 phần:
//  - Sự kiện (kết nối, ngắt, dừng, pin, lỗi): mỗi cái một dòng, có mốc thời gian.
//  - Thanh trạng thái lái: MỘT dòng ở cuối, vẽ lại 20 lần/giây bằng \r (không cuộn màn hình),
//    hiện từng 1% của 2 bên xích, số lệnh nhận được mỗi giây và sóng.
uint32_t lastLogMs = 0;
bool barShown = false;
#ifndef XE_BOARD_CAM
void netLog(const char *) {}
#endif
#define LOG(fmt, ...) do { lastLogMs = millis(); char _lb[200]; \
  snprintf(_lb, sizeof _lb, "[%6.1f] " fmt, lastLogMs / 1000.0, ##__VA_ARGS__); \
  Serial.printf("%s%s\n", barShown ? "\r\033[2K" : "", _lb); \
  barShown = false; netLog(_lb); } while (0)
#define LOG_IDLE_MS    30000   // nhịp tim: in khi 30 s không có log nào

// pct -100..100 → duty có dấu (-255..255), bù vùng chết PWM_MIN
int pctToDuty(int pct) {
  pct = constrain(pct, -100, 100);
  if (pct == 0) return 0;
  int maxDuty = (1 << PWM_BITS) - 1;
  int d = map(abs(pct), 1, 100, PWM_MIN, maxDuty);
  return pct > 0 ? d : -d;
}

void applyMotor(const Motor &m) {
  int d = m.inv ? -m.current : m.current;
  int maxDuty = (1 << PWM_BITS) - 1;
  if (locked && d == 0) {          // khoá cứng: nối tắt 2 đầu motor qua L298N → ghì bánh xích
#ifdef MOTOR_PWM_ON_IN
    ledcWrite(m.a, maxDuty); ledcWrite(m.b, maxDuty);
#else
    digitalWrite(m.a, HIGH); digitalWrite(m.b, HIGH);
    ledcWrite(m.en, maxDuty);
#endif
    return;
  }
#ifdef MOTOR_PWM_ON_IN
  // EN luôn bật bằng jumper: PWM chân IN theo chiều quay, chân kia về 0 (thả trôi lúc tắt xung)
  ledcWrite(m.a, d > 0 ? d : 0);
  ledcWrite(m.b, d < 0 ? -d : 0);
  return;
#endif
  if (d == 0) {                    // thả trôi (coast); đổi HIGH/HIGH nếu muốn phanh
    digitalWrite(m.a, LOW); digitalWrite(m.b, LOW);
  } else {
    digitalWrite(m.a, d > 0 ? HIGH : LOW);
    digitalWrite(m.b, d > 0 ? LOW : HIGH);
  }
  ledcWrite(m.en, abs(d));
}

void rampMotor(Motor &m) {
  int diff = m.target - m.current;
  // Đổi chiều: về 0 trước rồi mới quay ngược (đỡ dòng giật qua L298N)
  if ((m.current > 0 && m.target < 0) || (m.current < 0 && m.target > 0)) diff = -m.current;
  m.current += constrain(diff, -RAMP_STEP, RAMP_STEP);
  applyMotor(m);
}

void stopAll() { left.target = right.target = 0; cmdPctL = cmdPctR = 0; }

void handleCmd(const String &cmd) {
  lastCmdMs = millis();
  failsafeOn = false;
  if (cmd.length() >= 1 && cmd[0] == 's') { LOG("DỪNG  (nút)"); stopAll(); return; }
  int l, r, f, k;
  if (sscanf(cmd.c_str(), "f %d", &f) == 1) { setFlash(f); LOG("ĐÈN  %d%%", flashPct); return; }
  if (sscanf(cmd.c_str(), "k %d", &k) == 1) {
    bool want = k != 0;
    if (want != locked) {
      locked = want;
      if (locked) { stopAll(); left.current = right.current = 0; }   // phanh ngay, không chờ dốc giảm tốc
      LOG("%s", locked ? "KHOÁ  động cơ (phanh cứng)" : "MỞ   khoá động cơ");
    }
    return;
  }
  if (locked) { stopAll(); return; }   // đang khoá: bỏ qua lệnh lái
  if (sscanf(cmd.c_str(), "d %d %d", &l, &r) == 2) {
    if (batCritical()) {               // pin cạn: giới hạn tốc độ
      l = constrain(l, -BAT_CRIT_MAXPCT, BAT_CRIT_MAXPCT);
      r = constrain(r, -BAT_CRIT_MAXPCT, BAT_CRIT_MAXPCT);
    }
    left.target = pctToDuty(l);
    right.target = pctToDuty(r);
    cmdPctL = l; cmdPctR = r; cmdCount++;
  }
}

// Thanh có dấu: 10 ô lùi bên trái vạch giữa, 10 ô tiến bên phải. Vd +43% → [          |████▌     ]
void bar(char *out, int pct) {
  const char *FULL = "█", *HALF = "▌", *EMPTY = "·";
  int a = abs(pct), cells = a / 10, half = (a % 10) >= 5;
  char *p = out; *p++ = '[';
  for (int i = 9; i >= 0; i--) {             // nửa lùi: lấp từ giữa ra trái
    const char *c = (pct < 0 && i < cells) ? FULL : (pct < 0 && i == cells && half) ? HALF : EMPTY;
    p += sprintf(p, "%s", c);
  }
  *p++ = '|';
  for (int i = 0; i < 10; i++) {              // nửa tiến: lấp từ giữa ra phải
    const char *c = (pct > 0 && i < cells) ? FULL : (pct > 0 && i == cells && half) ? HALF : EMPTY;
    p += sprintf(p, "%s", c);
  }
  *p++ = ']'; *p = 0;
}

void drawBar(size_t nConn, uint32_t rate) {
  static char bl[80], br[80], line[256], last[256];
  bar(bl, cmdPctL); bar(br, cmdPctR);
  snprintf(line, sizeof line, "  TRÁI %s %+4d%%   PHẢI %s %+4d%%   %2lu lệnh/s  sóng %d dBm",
           bl, cmdPctL, br, cmdPctR, (unsigned long)rate, rssi);
  if (barShown && strcmp(line, last) == 0) return;   // không đổi → không vẽ lại (đỡ nhấp nháy)
  strcpy(last, line);
  Serial.printf("\r%s\033[K", line);   // ghi đè tại chỗ rồi xoá phần thừa, không xoá cả dòng trước
  barShown = true;
}

void logLine(const String &s) { LOG("%s", s.c_str()); }

size_t connCount() {
#ifdef XE_BOARD_CAM
  return netClients();
#else
  return bleServer ? bleServer.getConnectedCount() : 0;
#endif
}

#ifndef XE_BOARD_CAM
void setupBle() {
  BTStatus st = BLE.begin(BLE_NAME);
  if (!st) { LOG("LỖI  khởi động BLE: %s", st.toString()); return; }
  BLE.setPower(BLE_TX_DBM);
#ifndef HAS_NIMBLE_RSSI
  BLE.setCustomGapHandler([](void *ev, void *arg) -> int {
    if (*(esp_gap_ble_cb_event_t *)ev == ESP_GAP_BLE_READ_RSSI_COMPLETE_EVT) {
      auto *p = (esp_ble_gap_cb_param_t *)arg;
      if (p->read_rssi_cmpl.status == ESP_BT_STATUS_SUCCESS) rssiAsync = p->read_rssi_cmpl.rssi;
    }
    return 0;
  });
#endif
  bleServer = BLE.createServer();
  bleServer.onConnect([](BLEServer srv, const BLEConnInfo &c) {
    LOG("BLE  đã kết nối %s", c.getAddress().toString().c_str());
  });
  bleServer.onDisconnect([](BLEServer srv, const BLEConnInfo &c, uint8_t reason) {
    LOG("BLE  ngắt kết nối (0x%02X) → dừng xe", reason);
    stopAll(); if (flashPct > 0) setFlash(0);
    srv.startAdvertising();
  });
  BLEService svc = bleServer.createService(BLEUUID(BLE_SVC_UUID));
  BLECharacteristic cmd = svc.createCharacteristic(BLEUUID(BLE_CMD_UUID),
      BLEProperty::Write | BLEProperty::WriteNR, BLEPermission::WriteOpen);
  if (!cmd) LOG("LỖI  không tạo được đặc tính CMD (lệnh lái)");
  cmd.onWrite([](BLECharacteristic c, const BLEConnInfo &conn) { handleCmd(c.getStringValue()); });
  telChr = svc.createCharacteristic(BLEUUID(BLE_TEL_UUID),
      BLEProperty::Read | BLEProperty::Notify, BLEPermission::ReadOpen);   // quyền phải khớp thuộc tính, sai là thư viện từ chối âm thầm
  if (!telChr) LOG("LỖI  không tạo được đặc tính TEL (thông số)");
  telChr.setValue("t 0 0 0");
  st = bleServer.start();
  if (!st) { LOG("LỖI  khởi động GATT: %s", st.toString()); return; }
  BLEAdvertising adv = BLE.getAdvertising();
  adv.addServiceUUID(BLEUUID(BLE_SVC_UUID));
  st = adv.start();
  if (!st) { LOG("LỖI  phát tín hiệu BLE: %s", st.toString()); return; }
  LOG("BLE  sẵn sàng \"%s\" — chờ điện thoại", BLE_NAME);
}
#endif

void setupMotor(const Motor &m) {
#ifdef MOTOR_PWM_ON_IN
  ledcAttach(m.a, PWM_FREQ, PWM_BITS); ledcWrite(m.a, 0);
  ledcAttach(m.b, PWM_FREQ, PWM_BITS); ledcWrite(m.b, 0);
  return;
#endif
  pinMode(m.a, OUTPUT); pinMode(m.b, OUTPUT);
  digitalWrite(m.a, LOW); digitalWrite(m.b, LOW);
  ledcAttach(m.en, PWM_FREQ, PWM_BITS);
  ledcWrite(m.en, 0);
}

void setup() {
  Serial.begin(115200);
  delay(300);
  LOG("=== XE XÍCH khởi động · PWM %d Hz, min %d ===", PWM_FREQ, PWM_MIN);
  {
    esp_reset_reason_t r = esp_reset_reason();
    const char *why = r == ESP_RST_BROWNOUT ? "SỤT ÁP (pin yếu / motor kéo mạnh)" : r == ESP_RST_PANIC ? "lỗi chương trình (panic)"
                    : r == ESP_RST_TASK_WDT || r == ESP_RST_INT_WDT || r == ESP_RST_WDT ? "treo (watchdog)" : r == ESP_RST_SW ? "khởi động lại bằng phần mềm (OTA…)"
                    : r == ESP_RST_POWERON ? "bật nguồn" : "khác";
    LOG("Lý do khởi động lần này: %s (%d)", why, (int)r);
  }
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, !LED_ON);
  setupMotor(left);
  setupMotor(right);
#ifdef PIN_FLASH
  ledcAttach(PIN_FLASH, 5000, 8);
  setFlash(0);
#endif

  if (PIN_BAT >= 0) analogSetPinAttenuation(PIN_BAT, ADC_11db);   // đọc được tới ~2.5 V
  readBattery();
  if (batMv) LOG("PIN  %.2f V", batMv / 1000.0); else LOG("PIN  chưa lắp mạch đo (GPIO%d)", PIN_BAT);
#ifdef XE_BOARD_CAM
  netSetup();
  setFlash(FLASH_AUTO_PCT);   // bật Wi-Fi là bật đèn
#else
  setupBle();
#endif
}

void loop() {
#ifdef XE_BOARD_CAM
  netLoop();
#endif
  uint32_t now = millis();
  // Ép kiểu có dấu: lệnh BLE có thể đến (task khác) ngay sau khi đọc `now` → lastCmdMs > now;
  // trừ không dấu sẽ ra số khổng lồ và dừng xe nhầm.
  if ((int32_t)(now - lastCmdMs) > FAILSAFE_MS && !failsafeOn) {
    failsafeOn = true;
    if (connCount()) LOG("DỪNG  (mất lệnh > %d ms)", FAILSAFE_MS);
    stopAll();
  }

  // Thanh trạng thái lái: chỉ khi đang kết nối, vẽ lại theo thời gian thực
  static uint32_t lastBar = 0, lastRateMs = 0, lastCount = 0, rate = 0;
  if (now - lastRateMs >= 1000) { rate = cmdCount - lastCount; lastCount = cmdCount; lastRateMs = now; }
  if (now - lastBar >= 50) {    // 20 lần/giây = đúng nhịp điện thoại gửi lệnh
    lastBar = now;
    size_t n = connCount();
    if (n) drawBar(n, rate);
    else if (barShown) { Serial.print("\r\033[2K"); barShown = false; }
  }

  static uint32_t lastRamp = 0;
  if (now - lastRamp >= 10) { lastRamp = now; rampMotor(left); rampMotor(right); }

  static uint32_t lastTel = 0;
  if (now - lastTel >= 1000) {
    lastTel = now;
    size_t nConn = connCount();
    readBattery();
    static bool lowLogged = false, critLogged = false;
    if (batMv && batMv < BAT_LOW_MV && !lowLogged)  { lowLogged = true;  LOG("PIN  yếu %.2f V — nên sạc", batMv / 1000.0); }
    if (batCritical() && !critLogged)               { critLogged = true; LOG("PIN  cạn %.2f V → giới hạn tốc độ %d%%", batMv / 1000.0, BAT_CRIT_MAXPCT); }
    rssi = 0;
#ifdef XE_BOARD_CAM
    if (nConn) {
      rssi = netRssi();
      char buf[64];
      snprintf(buf, sizeof buf, "t %lu %d %d %d %d %d %d %lu", (unsigned long)now, left.current, right.current, batMv, rssi, flashPct, (int)locked, (unsigned long)netFrames());
      netSendTel(buf);
    }
#else
    if (nConn) {   // getConnections() chỉ giữ RSSI lúc mới nối → hỏi NimBLE mỗi giây
      auto cs = bleServer.getConnections();
#ifdef HAS_NIMBLE_RSSI
      int8_t v;
      if (!cs.empty() && ble_gap_conn_rssi(cs[0].getHandle(), &v) == 0) rssi = v;
#else
      if (!cs.empty()) {                         // gửi yêu cầu đo; số về sau vài ms, dùng số của lần trước
        esp_bd_addr_t a;
        cs[0].getAddress().toEspBdAddr(a);
        esp_ble_gap_read_rssi(a);
      }
      rssi = rssiAsync;
#endif
    }
    if (nConn && telChr) {
      char buf[64];
      snprintf(buf, sizeof buf, "t %lu %d %d %d %d %d %d", (unsigned long)now, left.current, right.current, batMv, rssi, flashPct, (int)locked);
      telChr.setValue(String(buf));
      telChr.notify();
      // Chẩn đoán: in 1 lần sau mỗi lần kết nối, rồi mỗi khi trạng thái nhận thông số đổi
      static int lastSub = -1;
      int sub = telChr.getSubscribedCount();
      if (sub != lastSub) {
        lastSub = sub;
        if (sub) LOG("TEL  điện thoại nhận thông số · pin %d mV · sóng %d dBm", batMv, rssi);
        else     LOG("TEL  điện thoại CHƯA đăng ký nhận thông số (sóng %d dBm)", rssi);
      }
    }
#endif
    if (!nConn && (int32_t)(millis() - lastLogMs) >= LOG_IDLE_MS) {   // nhịp tim: chỉ khi lâu không có log, chứng tỏ chương trình vẫn chạy
      LOG("…    vẫn chạy · %s · pin %.2f V · sóng %d dBm", nConn ? "đã kết nối" : "chờ kết nối", batMv / 1000.0, rssi);
    }
    digitalWrite(PIN_LED, nConn ? LED_ON : !digitalRead(PIN_LED)); // nháy = chờ kết nối
  }
}
