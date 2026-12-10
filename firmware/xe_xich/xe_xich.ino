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

void stopAll() { left.target = right.target = 0; }

void onWs(uint8_t num, WStype_t type, uint8_t *payload, size_t len) {
  switch (type) {
    case WStype_CONNECTED:    Serial.printf("[ws] client %u vào\n", num); break;
    case WStype_DISCONNECTED: Serial.printf("[ws] client %u ra\n", num); stopAll(); break;
    case WStype_TEXT: {
      lastCmdMs = millis();
      if (len >= 1 && payload[0] == 's') { stopAll(); break; }
      int l, r;
      if (sscanf((const char *)payload, "d %d %d", &l, &r) == 2) {
        left.target = pctToDuty(l);
        right.target = pctToDuty(r);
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
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, HIGH);
  setupMotor(left);
  setupMotor(right);

  WiFi.mode(WIFI_AP);
  WiFi.softAP(WIFI_SSID, WIFI_PASS, WIFI_CHANNEL);
  WiFi.setSleep(false);            // giảm trễ điều khiển
  Serial.printf("AP %s  IP %s\n", WIFI_SSID, WiFi.softAPIP().toString().c_str());

  http.on("/", []() { http.send_P(200, "text/html", UI_HTML); });
  http.onNotFound([]() { http.sendHeader("Location", "/"); http.send(302); });
  http.begin();
  ws.begin();
  ws.onEvent(onWs);
}

void loop() {
  http.handleClient();
  ws.loop();

  uint32_t now = millis();
  if (now - lastCmdMs > FAILSAFE_MS) stopAll();

  static uint32_t lastRamp = 0;
  if (now - lastRamp >= 10) { lastRamp = now; rampMotor(left); rampMotor(right); }

  static uint32_t lastTel = 0;
  if (now - lastTel >= 1000) {
    lastTel = now;
    char buf[32];
    snprintf(buf, sizeof buf, "t %lu %u", (unsigned long)now, ws.connectedClients());
    ws.broadcastTXT(buf);
    digitalWrite(PIN_LED, ws.connectedClients() ? LOW : !digitalRead(PIN_LED)); // nháy = chờ kết nối
  }
}
