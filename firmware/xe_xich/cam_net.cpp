// ESP32-CAM: xe tự phát Wi-Fi, phục vụ giao diện + điều khiển (WebSocket) + video MJPEG.
// Chỉ biên dịch khi build BOARD=cam (XE_BOARD_CAM). Các bo khác dùng Bluetooth trong xe_xich.ino.
//   http://192.168.4.1/        giao diện (ui/index.html, nén gzip sẵn trong ui_gz.h)
//   ws://192.168.4.1/ws        lệnh "d l r" / "s" / "f n" → xe;  "t ..." ← xe mỗi giây
//   http://192.168.4.1:81/stream   video MJPEG
//   http://192.168.4.1/log         log gần nhất (xem qua Wi-Fi, không cần cắm dây)
// Cập nhật firmware qua Wi-Fi: ArduinoOTA (make ota BOARD=cam), mật khẩu OTA_PASS.
// mDNS "_forma._tcp" (type=xe-tang, cam=81) để tay cầm tự tìm thấy xe.
// Nếu có wifi_secrets.h: vào thêm Wi-Fi nhà (http://xexich.local), Wi-Fi riêng vẫn phát.
#include "config.h"
#ifdef XE_BOARD_CAM
#include <Arduino.h>
#include <WiFi.h>
#include <NetworkServer.h>
#include <esp_wifi.h>
#include <esp_http_server.h>
#include <esp_camera.h>
#include <ESPmDNS.h>
#include <ArduinoOTA.h>
#include <lwip/sockets.h>
#include "net.h"
#include "ui_gz.h"
#include "apk_bin.h"

static httpd_handle_t web = nullptr;
static volatile int wsFd = -1;
static bool camOk = false;
static volatile uint32_t frames = 0;
static volatile bool otaBusy = false;

// ---- Log vòng 6 KB: giữ các dòng mới nhất cho trang /log ----
static char logBuf[6144];
static size_t logHead = 0;
static bool logWrapped = false;
static portMUX_TYPE logMux = portMUX_INITIALIZER_UNLOCKED;
void netLog(const char *line) {
  portENTER_CRITICAL(&logMux);
  for (const char *c = line;; c++) {
    char ch = *c ? *c : '\n';
    logBuf[logHead++] = ch;
    if (logHead >= sizeof logBuf) { logHead = 0; logWrapped = true; }
    if (!*c) break;
  }
  portEXIT_CRITICAL(&logMux);
}

// ---- Camera AI Thinker ----
static bool camInit() {
  camera_config_t c = {};
  c.pin_pwdn = 32; c.pin_reset = -1; c.pin_xclk = 0;
  c.pin_sccb_sda = 26; c.pin_sccb_scl = 27;
  c.pin_d7 = 35; c.pin_d6 = 34; c.pin_d5 = 39; c.pin_d4 = 36;
  c.pin_d3 = 21; c.pin_d2 = 19; c.pin_d1 = 18; c.pin_d0 = 5;
  c.pin_vsync = 25; c.pin_href = 23; c.pin_pclk = 22;
  c.xclk_freq_hz = 30000000;   // 30 MHz như lúc kiểm tra
  c.ledc_timer = LEDC_TIMER_3; c.ledc_channel = LEDC_CHANNEL_7;   // tránh kênh PWM motor
  c.pixel_format = PIXFORMAT_JPEG;
  c.frame_size = FRAMESIZE_UXGA;   // như code mẫu: khởi tạo khung lớn (bộ đệm đủ to) rồi mới hạ cỡ
  c.jpeg_quality = 10;
  c.fb_count = psramFound() ? 2 : 1;
  c.fb_location = psramFound() ? CAMERA_FB_IN_PSRAM : CAMERA_FB_IN_DRAM;
  c.grab_mode = CAMERA_GRAB_LATEST;   // luôn lấy khung mới nhất → trễ thấp
  // Khởi động lại bằng phần mềm (OTA) không cắt điện cảm biến → có khi nó kẹt, init lỗi.
  // Tắt/bật cảm biến qua chân PWDN (GPIO32) rồi mới init, lỗi thì thử lại tới 3 lần.
  esp_err_t e = ESP_FAIL;
  for (int i = 0; i < 5 && e != ESP_OK; i++) {
    pinMode(32, OUTPUT); digitalWrite(32, HIGH); delay(200 + 200 * i);   // tắt cảm biến, lần sau lâu hơn
    // Giải phóng bus SCCB (I2C) nếu cảm biến đang giữ SDA: nháy SCL 9 lần
    pinMode(26, INPUT_PULLUP); pinMode(27, OUTPUT_OPEN_DRAIN);
    for (int k = 0; k < 9; k++) { digitalWrite(27, LOW); delayMicroseconds(10); digitalWrite(27, HIGH); delayMicroseconds(10); }
    digitalWrite(32, LOW); delay(200);
    e = esp_camera_init(&c);
    if (e != ESP_OK) { logLine(String("LỖI  camera 0x") + String(e, HEX) + " (lần " + (i + 1) + ")"); esp_camera_deinit(); }
  }
  if (e != ESP_OK) {
    // Vẫn lỗi: khởi động lại cả mạch 1 lần (đếm trong RTC để không lặp mãi)
    static RTC_NOINIT_ATTR uint32_t camBoots;
    if (esp_reset_reason() != ESP_RST_SW || camBoots > 2) camBoots = 0;
    if (++camBoots <= 2) { logLine("LỖI  camera không lên → khởi động lại mạch"); delay(200); ESP.restart(); }
    return false;
  }
  sensor_t *s = esp_camera_sensor_get();
  if (s) {
    s->set_framesize(s, CAM_FRAME); s->set_quality(s, CAM_QUALITY);
    s->set_vflip(s, CAM_VFLIP); s->set_hmirror(s, CAM_HMIRROR);
    // Màu tự nhiên: giữ tương phản/độ đậm mặc định, bật bù tối góc ống kính, cân trắng tự động
    s->set_contrast(s, 0); s->set_saturation(s, 0);
    s->set_lenc(s, 0); s->set_whitebal(s, 1); s->set_awb_gain(s, 1); s->set_wb_mode(s, 0);
    s->set_ae_level(s, 0);
  }
  logLine(String("CAM  cảm biến PID 0x") + String(s ? s->id.PID : 0, HEX) + " · PSRAM " + (psramFound() ? "có" : "KHÔNG"));
  uint32_t t = millis();
  camera_fb_t *fb = esp_camera_fb_get();
  if (fb) { logLine(String("CAM  thử chụp OK: ") + fb->len + " byte, " + (millis() - t) + " ms"); esp_camera_fb_return(fb); }
  else logLine(String("LỖI  thử chụp KHÔNG ra hình sau ") + (millis() - t) + " ms (lỏng cáp camera / thiếu điện?)");
  return true;
}

// ---- Video MJPEG: task riêng, cổng 81, chỉ 1 người xem ----
// Không dùng esp_http_server cho video: nó chỉ có 1 task, 1 kết nối chết là mọi yêu cầu video phải xếp hàng.
// Ở đây kết nối mới luôn thay kết nối cũ → điện thoại tải lại trang là có hình ngay.
static void camTask(void *) {
  static const char HDR[] =
    "HTTP/1.1 200 OK\r\nContent-Type: multipart/x-mixed-replace;boundary=frame\r\n"
    "Access-Control-Allow-Origin: *\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n";
  NetworkServer srv(81);
  srv.begin(); srv.setNoDelay(true);
  NetworkClient cli;
  char part[96];
  int miss = 0, fails = 0;   // fails: số lần tắt/bật camera liên tiếp chưa cứu được
  for (;;) {
    NetworkClient n = srv.accept();
    if (n) {
      n.setTimeout(1);
      String req = n.readStringUntil('\n');
      uint32_t t0 = millis();                       // bỏ phần header còn lại
      while (millis() - t0 < 300) { String l = n.readStringUntil('\n'); if (l.length() <= 1) break; }
      if (req.indexOf("/stream") < 0) { n.print("HTTP/1.1 404 Not Found\r\nConnection: close\r\n\r\n"); n.stop(); }
      else {
        if (cli) { cli.stop(); logLine("CAM  người xem mới thay kết nối cũ"); }
        cli = n; cli.setNoDelay(true); cli.setTimeout(2);
        // Ghi quá 1.5 s (điện thoại tắt màn, mất sóng) → lỗi ngay thay vì treo cả task video
        struct timeval tv = {1, 500000};
        setsockopt(cli.fd(), SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
        cli.print(HDR);
        logLine("CAM  bắt đầu phát video");
      }
    }
    if (otaBusy) { if (cli) { cli.stop(); cli = NetworkClient(); } delay(100); continue; }
    if (!cli || !cli.connected()) {
      if (cli) { cli.stop(); cli = NetworkClient(); logLine("CAM  dừng phát video"); }
      delay(20); continue;
    }
    camera_fb_t *fb = esp_camera_fb_get();
    if (!fb) {
      if (miss == 0) logLine("CAM  không lấy được khung hình");
      if (++miss > 20) {

        miss = 0;
        if (++fails > 3) { logLine("LỖI  camera treo hẳn → khởi động lại cả mạch"); handleCmd("k 1"); delay(300); ESP.restart(); }
        logLine("LỖI  camera không ra hình → tắt/bật nguồn camera");
        esp_camera_deinit();
        pinMode(32, OUTPUT); digitalWrite(32, HIGH); delay(300); digitalWrite(32, LOW); delay(100);   // PWDN: cắt hẳn cảm biến
        camOk = camInit();
      }
      delay(50); continue;
    }
    miss = 0; fails = 0;
    int h = snprintf(part, sizeof part, "--frame\r\nContent-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n", (unsigned)fb->len);
    bool ok = cli.write((const uint8_t *)part, h) == (size_t)h
           && cli.write(fb->buf, fb->len) == fb->len
           && cli.write((const uint8_t *)"\r\n", 2) == 2;
    esp_camera_fb_return(fb);
    if (ok) frames++;
    else { cli.stop(); cli = NetworkClient(); logLine("CAM  mất người xem"); }
  }
}

// ---- Giao diện ----
static esp_err_t indexHandler(httpd_req_t *req) {
  httpd_resp_set_type(req, "text/html; charset=utf-8");
  httpd_resp_set_hdr(req, "Content-Encoding", "gzip");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  return httpd_resp_send(req, (const char *)UI_GZ, UI_GZ_LEN);
}

// App Android đi kèm firmware: app hỏi /app-ver, thấy mới hơn thì tải /app.apk về cài
static esp_err_t appVerHandler(httpd_req_t *req) {
  httpd_resp_set_type(req, "text/plain");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  char v[12]; snprintf(v, sizeof v, "%d", APK_VER);
  return httpd_resp_sendstr(req, v);
}
static esp_err_t appHandler(httpd_req_t *req) {
  if (!APK_LEN) { httpd_resp_send_404(req); return ESP_OK; }
  httpd_resp_set_type(req, "application/vnd.android.package-archive");
  httpd_resp_set_hdr(req, "Content-Disposition", "attachment; filename=\"xe-xich.apk\"");
  return httpd_resp_send(req, (const char *)APK_BIN, APK_LEN);
}

static esp_err_t logHandler(httpd_req_t *req) {
  httpd_resp_set_type(req, "text/plain; charset=utf-8");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  static char out[sizeof logBuf + 1];
  size_t n = 0;
  portENTER_CRITICAL(&logMux);
  if (logWrapped) { memcpy(out, logBuf + logHead, sizeof logBuf - logHead); n = sizeof logBuf - logHead; }
  memcpy(out + n, logBuf, logHead); n += logHead;
  portEXIT_CRITICAL(&logMux);
  return httpd_resp_send(req, out, n);
}

// ---- WebSocket lệnh ----
static esp_err_t wsHandler(httpd_req_t *req) {
  int fd = httpd_req_to_sockfd(req);
  if (req->method == HTTP_GET) {   // bắt tay xong
    wsFd = fd;
    logLine("WIFI điện thoại đã kết nối điều khiển");
    return ESP_OK;
  }
  httpd_ws_frame_t f = {};
  f.type = HTTPD_WS_TYPE_TEXT;
  if (httpd_ws_recv_frame(req, &f, 0) != ESP_OK) return ESP_FAIL;
  if (f.len == 0 || f.len > 63) return ESP_OK;
  char buf[64];
  f.payload = (uint8_t *)buf;
  if (httpd_ws_recv_frame(req, &f, f.len) != ESP_OK) return ESP_FAIL;
  buf[f.len] = 0;
  wsFd = fd;   // điện thoại mới nhất là người lái
  if (f.type == HTTPD_WS_TYPE_TEXT) handleCmd(String(buf));
  return ESP_OK;
}

struct TelJob { int fd; char txt[64]; };
static void telSend(void *arg) {
  TelJob *j = (TelJob *)arg;
  httpd_ws_frame_t f = {};
  f.final = true; f.type = HTTPD_WS_TYPE_TEXT;
  f.payload = (uint8_t *)j->txt; f.len = strlen(j->txt);
  httpd_ws_send_frame_async(web, j->fd, &f);
  delete j;
}

size_t netClients() {
  int fd = wsFd;
  if (fd < 0 || !web) return 0;
  if (httpd_ws_get_fd_info(web, fd) != HTTPD_WS_CLIENT_WEBSOCKET) {
    wsFd = -1;
    logLine("WIFI điện thoại ngắt điều khiển → dừng xe");
    return 0;
  }
  return 1;
}

void netSendTel(const char *txt) {
  int fd = wsFd;
  if (fd < 0 || !web) return;
  TelJob *j = new TelJob{fd, {0}};
  strlcpy(j->txt, txt, sizeof j->txt);
  if (httpd_queue_work(web, telSend, j) != ESP_OK) delete j;
}

uint32_t netFrames() { return frames; }

int8_t netRssi() {
  if (WiFi.status() == WL_CONNECTED) return WiFi.RSSI();   // đang vào Wi-Fi nhà
  wifi_sta_list_t l = {};
  if (esp_wifi_ap_get_sta_list(&l) == ESP_OK && l.num > 0) return l.sta[0].rssi;
  return 0;
}

void netSetup() {
  camOk = camInit();
  if (camOk) logLine("CAM  sẵn sàng");

  WiFi.persistent(false);
  bool home = false;
  if (strlen(HOME_WIFI_SSID)) {
    WiFi.mode(WIFI_AP_STA);
    WiFi.setSleep(false);
    logLine(String("WIFI đang vào mạng nhà \"") + HOME_WIFI_SSID + "\"…");
    WiFi.begin(HOME_WIFI_SSID, HOME_WIFI_PASS);
    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < WIFI_STA_TIMEOUT) delay(100);
    home = WiFi.status() == WL_CONNECTED;
    if (home) {
      WiFi.setAutoReconnect(true);
      logLine("WIFI đã vào mạng nhà → mở http://" + WiFi.localIP().toString() + "  hoặc http://" MDNS_NAME ".local");
    } else {
      logLine("WIFI không vào được mạng nhà → chỉ phát Wi-Fi riêng");
      WiFi.disconnect(true);
    }
  }
  if (!home) WiFi.mode(WIFI_AP);
  WiFi.setSleep(false);   // trễ thấp cho lệnh lái
  // Khi đang vào mạng nhà, Wi-Fi riêng chạy cùng kênh với mạng nhà (ESP32 chỉ có 1 radio).
  WiFi.softAP(WIFI_SSID, WIFI_PASS, home ? WiFi.channel() : WIFI_CHANNEL, 0, 2);
  logLine(String("WIFI phát \"") + WIFI_SSID + "\" mật khẩu \"" + WIFI_PASS + "\" → mở http://" + WiFi.softAPIP().toString());
  if (MDNS.begin(MDNS_NAME)) {
    MDNS.addService("http", "tcp", 80);
    MDNS.addService("forma", "tcp", 80);              // tay cầm tìm sản phẩm qua dịch vụ này
    MDNS.addServiceTxt("forma", "tcp", "type", "xe-tang");
    MDNS.addServiceTxt("forma", "tcp", "name", "Xe tăng");
    MDNS.addServiceTxt("forma", "tcp", "cam", "81");
  }

  // ---- Cập nhật firmware qua Wi-Fi ----
  ArduinoOTA.setHostname(MDNS_NAME);
  ArduinoOTA.setPassword(OTA_PASS);
  ArduinoOTA.setMdnsEnabled(false);                   // mDNS đã mở ở trên
  MDNS.enableArduino(3232, true);
  ArduinoOTA.onStart([]() { otaBusy = true; handleCmd("k 1"); logLine("OTA  bắt đầu nạp firmware qua Wi-Fi — khoá động cơ"); });
  ArduinoOTA.onEnd([]() { logLine("OTA  xong → khởi động lại"); });
  ArduinoOTA.onError([](ota_error_t e) { otaBusy = false; logLine(String("LỖI  OTA ") + (int)e); });
  ArduinoOTA.begin();

  httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
  cfg.server_port = 80; cfg.ctrl_port = 32768;
  cfg.lru_purge_enable = true;
  if (httpd_start(&web, &cfg) == ESP_OK) {
    httpd_uri_t ui = {}; ui.uri = "/"; ui.method = HTTP_GET; ui.handler = indexHandler;
    httpd_register_uri_handler(web, &ui);
    httpd_uri_t ws = {}; ws.uri = "/ws"; ws.method = HTTP_GET; ws.handler = wsHandler; ws.is_websocket = true;
    httpd_register_uri_handler(web, &ws);
    httpd_uri_t lg = {}; lg.uri = "/log"; lg.method = HTTP_GET; lg.handler = logHandler;
    httpd_register_uri_handler(web, &lg);
    httpd_uri_t av = {}; av.uri = "/app-ver"; av.method = HTTP_GET; av.handler = appVerHandler;
    httpd_register_uri_handler(web, &av);
    httpd_uri_t ap = {}; ap.uri = "/app.apk"; ap.method = HTTP_GET; ap.handler = appHandler;
    httpd_register_uri_handler(web, &ap);
  } else logLine("LỖI  không mở được web server cổng 80");

  // Không ghim lõi 0 (lõi Wi-Fi): để FreeRTOS chọn lõi rảnh, ưu tiên 2 > loop() → video không bị lái xe giành CPU
  if (camOk) xTaskCreatePinnedToCore(camTask, "cam", 6144, nullptr, 2, nullptr, tskNO_AFFINITY);
}

void netLoop() { ArduinoOTA.handle();
}
#endif
