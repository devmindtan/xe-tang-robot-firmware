// Firmware xe xích robot — ESP32-C3 + L298N, điều khiển bằng điện thoại qua Bluetooth LE.
// Giao diện: ui/index.html (đăng trên GitHub Pages), dùng Web Bluetooth của Chrome Android.
// Giao thức (text, ghi vào đặc tính CMD):  "d <trai> <phai>"  mỗi giá trị -100..100 (%), ~20 lần/giây
//                                          "s"                dừng ngay
// Xe → điện thoại (notify đặc tính TEL) mỗi giây: "t <ms_uptime> <trai_duty> <phai_duty> <pin_mV> <rssi_dBm>"
//   pin_mV = 0 khi chưa lắp mạch đo; rssi = 0 khi chưa đọc được.
#include <BLE.h>
#include <host/ble_gap.h>   // đọc RSSI trực tiếp từ NimBLE
#include "config.h"

struct Motor { uint8_t en, a, b; bool inv; int target; int current; };
Motor left  = {PIN_ENA, PIN_IN1, PIN_IN2, INVERT_LEFT,  0, 0};
Motor right = {PIN_ENB, PIN_IN3, PIN_IN4, INVERT_RIGHT, 0, 0};

volatile uint32_t lastCmdMs = 0;
bool failsafeOn = true;       // true = đang dừng vì không có lệnh
int lastPctL = 999, lastPctR = 999;
BLEServer bleServer;
BLECharacteristic telChr;
int batMv = 0;        // điện áp pin đã lọc (mV), 0 = chưa có mạch đo
int8_t rssi = 0;      // sóng BLE của điện thoại đang nối (dBm)

// Đọc pin: trung bình 16 mẫu, lọc trượt để bỏ dao động khi motor kéo
void readBattery() {
  uint32_t sum = 0;
  for (int i = 0; i < 16; i++) sum += analogReadMilliVolts(PIN_BAT);
  float mv = sum / 16.0f * (BAT_R1 + BAT_R2) / BAT_R2 * BAT_CAL;
  if (mv < 5500 || mv > 9500) { batMv = 0; return; }   // ngoài dải 2S: chưa lắp mạch chia áp (chân thả nổi đọc ~4.5 V)
  batMv = batMv ? (int)(batMv * 0.8f + mv * 0.2f) : (int)mv;
}
bool batCritical() { return batMv && batMv < BAT_CRIT_MV; }

// Log ra Serial (115200): mốc thời gian + nội dung. Xem bằng `make monitor`.
// Log gọn: chỉ in sự kiện (kết nối, ngắt, dừng, lỗi) và lệnh lái đã lọc; nhịp tim chỉ khi im lặng lâu.
uint32_t lastLogMs = 0;
#define LOG(fmt, ...) do { lastLogMs = millis(); Serial.printf("[%6.1f] " fmt "\n", lastLogMs / 1000.0, ##__VA_ARGS__); } while (0)
#define LOG_DRIVE_MS   400     // lệnh lái: in tối đa 1 dòng / 400 ms
#define LOG_DRIVE_STEP 10      // … và chỉ khi một bên đổi ≥ 10 %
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

void stopAll() { left.target = right.target = 0; lastPctL = lastPctR = 0; }

void handleCmd(const String &cmd) {
  lastCmdMs = millis();
  failsafeOn = false;
  if (cmd.length() >= 1 && cmd[0] == 's') { LOG("DỪNG  (nút)"); stopAll(); return; }
  int l, r;
  if (sscanf(cmd.c_str(), "d %d %d", &l, &r) == 2) {
    if (batCritical()) {               // pin cạn: giới hạn tốc độ
      l = constrain(l, -BAT_CRIT_MAXPCT, BAT_CRIT_MAXPCT);
      r = constrain(r, -BAT_CRIT_MAXPCT, BAT_CRIT_MAXPCT);
    }
    left.target = pctToDuty(l);
    right.target = pctToDuty(r);
    static uint32_t lastDriveLog = 0;
    bool stopped = (l == 0 && r == 0), wasStopped = (lastPctL == 0 && lastPctR == 0);
    bool bigChange = abs(l - lastPctL) >= LOG_DRIVE_STEP || abs(r - lastPctR) >= LOG_DRIVE_STEP;
    if (stopped != wasStopped || (bigChange && millis() - lastDriveLog >= LOG_DRIVE_MS)) {
      if (stopped) LOG("LÁI  đứng yên");
      else         LOG("LÁI  trái %4d%%  phải %4d%%", l, r);
      lastDriveLog = millis(); lastPctL = l; lastPctR = r;
    }
  }
}

void setupBle() {
  BTStatus st = BLE.begin(BLE_NAME);
  if (!st) { LOG("LỖI  khởi động BLE: %s", st.toString()); return; }
  BLE.setPower(BLE_TX_DBM);
  bleServer = BLE.createServer();
  bleServer.onConnect([](BLEServer srv, const BLEConnInfo &c) {
    LOG("BLE  đã kết nối %s", c.getAddress().toString().c_str());
  });
  bleServer.onDisconnect([](BLEServer srv, const BLEConnInfo &c, uint8_t reason) {
    LOG("BLE  ngắt kết nối (0x%02X) → dừng xe", reason);
    stopAll();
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

void setupMotor(const Motor &m) {
  pinMode(m.a, OUTPUT); pinMode(m.b, OUTPUT);
  digitalWrite(m.a, LOW); digitalWrite(m.b, LOW);
  ledcAttach(m.en, PWM_FREQ, PWM_BITS);
  ledcWrite(m.en, 0);
}

void setup() {
  Serial.begin(115200);
  delay(300);
  LOG("=== XE XÍCH khởi động · PWM %d Hz, min %d ===", PWM_FREQ, PWM_MIN);
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, HIGH);
  setupMotor(left);
  setupMotor(right);

  analogSetPinAttenuation(PIN_BAT, ADC_11db);   // đọc được tới ~2.5 V
  readBattery();
  if (batMv) LOG("PIN  %.2f V", batMv / 1000.0); else LOG("PIN  chưa lắp mạch đo (GPIO%d)", PIN_BAT);
  setupBle();
}

void loop() {
  uint32_t now = millis();
  // Ép kiểu có dấu: lệnh BLE có thể đến (task khác) ngay sau khi đọc `now` → lastCmdMs > now;
  // trừ không dấu sẽ ra số khổng lồ và dừng xe nhầm.
  if ((int32_t)(now - lastCmdMs) > FAILSAFE_MS && !failsafeOn) {
    failsafeOn = true;
    if (bleServer && bleServer.getConnectedCount()) LOG("DỪNG  (mất lệnh > %d ms)", FAILSAFE_MS);
    stopAll();
  }

  static uint32_t lastRamp = 0;
  if (now - lastRamp >= 10) { lastRamp = now; rampMotor(left); rampMotor(right); }

  static uint32_t lastTel = 0;
  if (now - lastTel >= 1000) {
    lastTel = now;
    size_t nConn = bleServer ? bleServer.getConnectedCount() : 0;
    readBattery();
    static bool lowLogged = false, critLogged = false;
    if (batMv && batMv < BAT_LOW_MV && !lowLogged)  { lowLogged = true;  LOG("PIN  yếu %.2f V — nên sạc", batMv / 1000.0); }
    if (batCritical() && !critLogged)               { critLogged = true; LOG("PIN  cạn %.2f V → giới hạn tốc độ %d%%", batMv / 1000.0, BAT_CRIT_MAXPCT); }
    rssi = 0;
    if (nConn) {   // getConnections() chỉ giữ RSSI lúc mới nối → hỏi NimBLE mỗi giây
      auto cs = bleServer.getConnections();
      int8_t v;
      if (!cs.empty() && ble_gap_conn_rssi(cs[0].getHandle(), &v) == 0) rssi = v;
    }
    if (nConn && telChr) {
      char buf[48];
      snprintf(buf, sizeof buf, "t %lu %d %d %d %d", (unsigned long)now, left.current, right.current, batMv, rssi);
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
    if ((int32_t)(millis() - lastLogMs) >= LOG_IDLE_MS) {   // nhịp tim: chỉ khi lâu không có log, chứng tỏ chương trình vẫn chạy
      LOG("…    vẫn chạy · %s · pin %.2f V · sóng %d dBm", nConn ? "đã kết nối" : "chờ kết nối", batMv / 1000.0, rssi);
    }
    digitalWrite(PIN_LED, nConn ? LOW : !digitalRead(PIN_LED)); // nháy = chờ kết nối
  }
}
