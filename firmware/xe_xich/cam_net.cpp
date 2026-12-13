// ESP32-CAM: xe tự phát Wi-Fi, phục vụ giao diện + điều khiển (WebSocket) + video MJPEG.
// Chỉ biên dịch khi build BOARD=cam (XE_BOARD_CAM). Các bo khác dùng Bluetooth trong xe_xich.ino.
//   http://192.168.4.1/        giao diện (ui/index.html, nén gzip sẵn trong ui_gz.h)
//   ws://192.168.4.1/ws        lệnh "d l r" / "s" / "f n" → xe;  "t ..." ← xe mỗi giây
//   http://192.168.4.1:81/stream   video MJPEG
// Nếu có wifi_secrets.h: vào thêm Wi-Fi nhà (http://xexich.local), Wi-Fi riêng vẫn phát.
#include "config.h"
#ifdef XE_BOARD_CAM
#include <Arduino.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_http_server.h>
#include <esp_camera.h>
#include <ESPmDNS.h>
#include "net.h"
#include "ui_gz.h"

static httpd_handle_t web = nullptr, cam = nullptr;
static volatile int wsFd = -1;
static bool camOk = false;
static volatile uint32_t frames = 0;
static volatile uint32_t streamGen = 0;   // phiên video mới → phiên cũ tự thoát

// ---- Camera AI Thinker ----
static bool camInit() {
  camera_config_t c = {};
  c.pin_pwdn = 32; c.pin_reset = -1; c.pin_xclk = 0;
  c.pin_sccb_sda = 26; c.pin_sccb_scl = 27;
  c.pin_d7 = 35; c.pin_d6 = 34; c.pin_d5 = 39; c.pin_d4 = 36;
  c.pin_d3 = 21; c.pin_d2 = 19; c.pin_d1 = 18; c.pin_d0 = 5;
  c.pin_vsync = 25; c.pin_href = 23; c.pin_pclk = 22;
  c.xclk_freq_hz = 20000000;
  c.ledc_timer = LEDC_TIMER_3; c.ledc_channel = LEDC_CHANNEL_7;   // tránh kênh PWM motor
  c.pixel_format = PIXFORMAT_JPEG;
  c.frame_size = CAM_FRAME;
  c.jpeg_quality = CAM_QUALITY;
  c.fb_count = psramFound() ? 2 : 1;
  c.fb_location = psramFound() ? CAMERA_FB_IN_PSRAM : CAMERA_FB_IN_DRAM;
  c.grab_mode = CAMERA_GRAB_LATEST;   // luôn lấy khung mới nhất → trễ thấp
  esp_err_t e = esp_camera_init(&c);
  if (e != ESP_OK) { logLine(String("LỖI  camera 0x") + String(e, HEX)); return false; }
  sensor_t *s = esp_camera_sensor_get();
  if (s) { s->set_vflip(s, CAM_VFLIP); s->set_hmirror(s, CAM_HMIRROR); }
  return true;
}

// ---- Video MJPEG (server riêng cổng 81 để không chặn lệnh lái) ----
static esp_err_t streamHandler(httpd_req_t *req) {
  static const char *BOUND = "\r\n--frame\r\nContent-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n";
  httpd_resp_set_type(req, "multipart/x-mixed-replace;boundary=frame");
  httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
  uint32_t gen = ++streamGen;
  logLine("CAM  bắt đầu phát video");
  char hdr[96];
  int miss = 0;
  while (gen == streamGen) {
    camera_fb_t *fb = esp_camera_fb_get();
    if (!fb) {
      if (++miss > 20) { logLine("LỖI  camera không ra hình → khởi động lại camera"); esp_camera_deinit(); camOk = camInit(); miss = 0; if (!camOk) break; }
      delay(50); continue;
    }
    miss = 0;
    int n = snprintf(hdr, sizeof hdr, BOUND, (unsigned)fb->len);
    esp_err_t r = httpd_resp_send_chunk(req, hdr, n);
    if (r == ESP_OK) r = httpd_resp_send_chunk(req, (const char *)fb->buf, fb->len);
    esp_camera_fb_return(fb);
    if (r != ESP_OK) break;
    frames++;   // điện thoại đóng trang
  }
  logLine("CAM  dừng phát video");
  return ESP_OK;
}

// ---- Ảnh đơn: UI tải liên tục từng khung (ổn định trên Chrome hơn MJPEG) ----
static esp_err_t jpgHandler(httpd_req_t *req) {
  camera_fb_t *fb = esp_camera_fb_get();
  if (!fb) { httpd_resp_send_500(req); return ESP_FAIL; }
  httpd_resp_set_type(req, "image/jpeg");
  httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  esp_err_t r = httpd_resp_send(req, (const char *)fb->buf, fb->len);
  esp_camera_fb_return(fb);
  if (r == ESP_OK) frames++;
  return r;
}

// ---- Giao diện ----
static esp_err_t indexHandler(httpd_req_t *req) {
  httpd_resp_set_type(req, "text/html; charset=utf-8");
  httpd_resp_set_hdr(req, "Content-Encoding", "gzip");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  return httpd_resp_send(req, (const char *)UI_GZ, UI_GZ_LEN);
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
  if (MDNS.begin(MDNS_NAME)) MDNS.addService("http", "tcp", 80);

  httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
  cfg.server_port = 80; cfg.ctrl_port = 32768;
  cfg.lru_purge_enable = true;
  if (httpd_start(&web, &cfg) == ESP_OK) {
    httpd_uri_t ui = {}; ui.uri = "/"; ui.method = HTTP_GET; ui.handler = indexHandler;
    httpd_register_uri_handler(web, &ui);
    httpd_uri_t ws = {}; ws.uri = "/ws"; ws.method = HTTP_GET; ws.handler = wsHandler; ws.is_websocket = true;
    httpd_register_uri_handler(web, &ws);
  } else logLine("LỖI  không mở được web server cổng 80");

  if (camOk) {
    httpd_config_t c2 = HTTPD_DEFAULT_CONFIG();
    c2.server_port = 81; c2.ctrl_port = 32769;
    c2.send_wait_timeout = 2;   // điện thoại tắt màn hình/mất sóng → thoát nhanh, không treo cổng video
    c2.lru_purge_enable = true;
    if (httpd_start(&cam, &c2) == ESP_OK) {
      httpd_uri_t st = {}; st.uri = "/stream"; st.method = HTTP_GET; st.handler = streamHandler;
      httpd_register_uri_handler(cam, &st);
      httpd_uri_t jp = {}; jp.uri = "/jpg"; jp.method = HTTP_GET; jp.handler = jpgHandler;
      httpd_register_uri_handler(cam, &jp);
    }
  }
}
#endif
