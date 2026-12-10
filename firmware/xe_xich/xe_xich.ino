// Firmware xe xích robot — ESP32-C3 + L298N, điều khiển bằng trình duyệt điện thoại qua WebSocket.
// Giao thức (text, điện thoại → xe):  "d <trai> <phai>"  mỗi giá trị -100..100 (%), gửi ~20 lần/giây
//                                      "s"                dừng ngay
// Xe → điện thoại: "t <ms_uptime> <so_client>" mỗi giây (telemetry, dùng để hiện trạng thái kết nối).
#include <WiFi.h>
#include <WebServer.h>
#include <WebSocketsServer.h>
#include "config.h"
#include "ui_html.h"   // sinh bởi tools/embed_ui.py từ ui/index.html

WebServer http(80);
WebSocketsServer ws(81);

struct Motor { uint8_t en, a, b; bool inv; int target; int current; };
Motor left  = {PIN_ENA, PIN_IN1, PIN_IN2, INVERT_LEFT,  0, 0};
Motor right = {PIN_ENB, PIN_IN3, PIN_IN4, INVERT_RIGHT, 0, 0};

uint32_t lastCmdMs = 0;
bool failsafeOn = true;       // true = đang dừng vì không có lệnh
int lastPctL = 999, lastPctR = 999;

// Log ra Serial (115200): mốc thời gian + nội dung. Xem bằng `make monitor`.
#define LOG(fmt, ...) Serial.printf("[%7.2f] " fmt "\n", millis() / 1000.0, ##__VA_ARGS__)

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

void onWs(uint8_t num, WStype_t type, uint8_t *payload, size_t len) {
  switch (type) {
    case WStype_CONNECTED: {
      IPAddress ip = ws.remoteIP(num);
      LOG("WEB  #%u kết nối từ %s (tổng %u)", num, ip.toString().c_str(), ws.connectedClients());
      break;
    }
    case WStype_DISCONNECTED:
      LOG("WEB  #%u ngắt kết nối → dừng xe", num); stopAll(); break;
    case WStype_TEXT: {
      lastCmdMs = millis();
      if (failsafeOn) { failsafeOn = false; LOG("LỆNH nhận lại tín hiệu điều khiển"); }
      if (len >= 1 && payload[0] == 's') { LOG("NÚT  DỪNG"); stopAll(); break; }
      int l, r;
      if (sscanf((const char *)payload, "d %d %d", &l, &r) == 2) {
        left.target = pctToDuty(l);
        right.target = pctToDuty(r);
        // Chỉ in khi giá trị đổi ≥ 5% (hoặc về 0) để log không bị tràn 20 dòng/giây
        if (abs(l - lastPctL) >= 5 || abs(r - lastPctR) >= 5 || ((l == 0) != (lastPctL == 0)) || ((r == 0) != (lastPctR == 0))) {
          LOG("LÁI  trái %4d%%  phải %4d%%  → duty %4d / %4d", l, r, left.target, right.target);
          lastPctL = l; lastPctR = r;
        }
      }
      break;
    }
    default: break;
  }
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
  LOG("=== XE XÍCH khởi động — ESP32-C3, chip rev %d, CPU %lu MHz ===", ESP.getChipRevision(), (unsigned long)ESP.getCpuFreqMHz());
  LOG("CHÂN ENA=%d IN1=%d IN2=%d IN3=%d IN4=%d ENB=%d · PWM %d Hz %d bit, min %d", PIN_ENA, PIN_IN1, PIN_IN2, PIN_IN3, PIN_IN4, PIN_ENB, PWM_FREQ, PWM_BITS, PWM_MIN);
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, HIGH);
  setupMotor(left);
  setupMotor(right);

  WiFi.mode(WIFI_AP);
  WiFi.softAP(WIFI_SSID, WIFI_PASS, WIFI_CHANNEL);
  WiFi.setSleep(false);            // giảm trễ điều khiển
  // ESP32-C3 Super Mini: ăng-ten trên bo kém, phát công suất mặc định (~20 dBm) thì sóng méo, điện thoại
  // không thấy mạng. Hạ xuống 8.5 dBm là cách sửa phổ biến; vẫn đủ xa cho xe chạy quanh nhà.
  WiFi.setTxPower(WIFI_TX_POWER);
  LOG("WIFI phát mạng \"%s\" kênh %d, công suất %.1f dBm · mở http://%s", WIFI_SSID, WIFI_CHANNEL, WiFi.getTxPower() / 4.0, WiFi.softAPIP().toString().c_str());
  WiFi.onEvent([](WiFiEvent_t e, WiFiEventInfo_t info) {
    const uint8_t *m = info.wifi_ap_staconnected.mac;
    LOG("WIFI điện thoại vào mạng  %02X:%02X:%02X:%02X:%02X:%02X", m[0], m[1], m[2], m[3], m[4], m[5]);
  }, ARDUINO_EVENT_WIFI_AP_STACONNECTED);
  WiFi.onEvent([](WiFiEvent_t e, WiFiEventInfo_t info) {
    const uint8_t *m = info.wifi_ap_stadisconnected.mac;
    LOG("WIFI điện thoại rời mạng  %02X:%02X:%02X:%02X:%02X:%02X", m[0], m[1], m[2], m[3], m[4], m[5]);
  }, ARDUINO_EVENT_WIFI_AP_STADISCONNECTED);

  http.on("/", []() { LOG("HTTP gửi giao diện cho %s", http.client().remoteIP().toString().c_str()); http.send_P(200, "text/html", UI_HTML); });
  http.onNotFound([]() { http.sendHeader("Location", "/"); http.send(302); });
  http.begin();
  ws.begin();
  ws.onEvent(onWs);
  LOG("SẴN SÀNG · web cổng 80, websocket cổng 81");
}

void loop() {
  http.handleClient();
  ws.loop();

  uint32_t now = millis();
  if (now - lastCmdMs > FAILSAFE_MS && !failsafeOn) {
    failsafeOn = true;
    LOG("AN TOÀN mất lệnh > %d ms → dừng xe", FAILSAFE_MS);
    stopAll();
  }

  static uint32_t lastRamp = 0;
  if (now - lastRamp >= 10) { lastRamp = now; rampMotor(left); rampMotor(right); }

  static uint32_t lastTel = 0;
  if (now - lastTel >= 1000) {
    lastTel = now;
    char buf[32];
    snprintf(buf, sizeof buf, "t %lu %u", (unsigned long)now, ws.connectedClients());
    ws.broadcastTXT(buf);
    static uint32_t lastHb = 0;
    if (now - lastHb >= 5000) {   // nhịp tim 5 giây/lần: chứng tỏ chương trình vẫn chạy
      lastHb = now;
      LOG("NHỊP wifi %d máy · web %u · motor trái %d phải %d · RAM trống %lu B",
          WiFi.softAPgetStationNum(), ws.connectedClients(), left.current, right.current, (unsigned long)ESP.getFreeHeap());
    }
    digitalWrite(PIN_LED, ws.connectedClients() ? LOW : !digitalRead(PIN_LED)); // nháy = chờ kết nối
  }
}
