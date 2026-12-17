// Cấu hình phần cứng — xe xích robot (thiết kế 3D: forma-designs/products/xe-tang-robot)
// Bo: ESP32-C3 Super Mini · Driver: L298N · 2 motor TT vàng 1:48 · Pin 2×18650 (7.4 V)
#pragma once

// ---- Bluetooth LE: điện thoại mở giao diện web (GitHub Pages, https) rồi bấm "Kết nối xe" ----
// Wi-Fi của điện thoại để trống cho mạng nhà / 4G. UUID phải khớp với ui/index.html.
#define BLE_NAME      "XeXich-Robot"
#define BLE_SVC_UUID  "6e1a0001-7c3b-4f1e-9b8a-5a1d2c3e4f60"
#define BLE_CMD_UUID  "6e1a0002-7c3b-4f1e-9b8a-5a1d2c3e4f60"   // điện thoại → xe (ghi)
#define BLE_TEL_UUID  "6e1a0003-7c3b-4f1e-9b8a-5a1d2c3e4f60"   // xe → điện thoại (notify)
#define BLE_TX_DBM    6     // công suất phát BLE (dBm); hạ xuống nếu bo Super Mini bị lỗi sóng như Wi-Fi

// ---- Chân L298N ----
// Bỏ jumper ENA/ENB trên L298N để PWM điều tốc. Chọn bo bằng FQBN khi build (make BOARD=...).
#if CONFIG_IDF_TARGET_ESP32C3
// ESP32-C3 Super Mini. Tránh strapping GPIO2/8/9, UART 20/21, USB 18/19.
#define PIN_ENA  3   // PWM motor trái
#define PIN_IN1  4
#define PIN_IN2  5
#define PIN_IN3  6
#define PIN_IN4  7
#define PIN_ENB  10  // PWM motor phải
#define PIN_LED  8   // LED xanh trên bo
#define LED_ON   LOW
#define PIN_BAT  1   // ADC đo pin
#elif defined(XE_BOARD_CAM)
// ESP32-CAM (AI Thinker), chạy Wi-Fi + camera (cam_net.cpp), không Bluetooth.
// Chân trống: 2, 3, 4, 12, 13, 14, 15 (16 dành cho PSRAM của camera).
// GPIO3 (U0R) là chân nhận cổng nạp; log chỉ cần TX nên sau khởi động dùng làm IN3 → TẮT PIN khi nạp.
// ENA/ENB ở GPIO12/GPIO2: THẤP lúc khởi động → bánh không tự quay khi bật công tắc.
// Không đo pin: các chân ADC còn trống đều là ADC2, bị Wi-Fi chiếm.
// Dây chốt: ENA→12, IN1→15, IN2→14, IN3→13, IN4→U0R, ENB→2. Motor trái nằm ở OUT3/OUT4
// nên code lấy nhóm ENB/IN3/IN4 làm bên trái; chiều quay đã kiểm tra đúng trên xe.
#define PIN_ENA  2   // PWM motor trái  (chân ENB của L298N)
#define PIN_IN1  3   // U0R             (IN4)
#define PIN_IN2  13  //                 (IN3)
#define PIN_IN3  15  //                 (IN1)
#define PIN_IN4  14  //                 (IN2)
#define PIN_ENB  12  // PWM motor phải  (chân ENA của L298N)
#define INVERT_LEFT  true
#define INVERT_RIGHT true
#define PIN_FLASH 4  // đèn flash trắng trên bo
#define FLASH_AUTO_PCT 100   // độ sáng đèn khi bật Wi-Fi (0 = tắt); đèn nóng, có thể hạ xuống 30–50
#define PIN_LED  33  // LED đỏ nhỏ mặt sau
#define LED_ON   LOW
#define PIN_BAT  -1  // không đo pin

// Wi-Fi — 2 cách dùng:
//  1) Xe tự phát Wi-Fi (luôn có): điện thoại vào "XeXich-CAM" rồi mở http://192.168.4.1
//  2) Xe vào Wi-Fi nhà: chép wifi_secrets.example.h → wifi_secrets.h (không lên git), điền tên + mật khẩu.
//     Xe vào được mạng nhà thì mở http://xexich.local hoặc IP in ra ở log; vẫn phát Wi-Fi riêng song song.
//     Không vào được trong WIFI_STA_TIMEOUT ms thì chỉ phát Wi-Fi riêng như cách 1.
#if __has_include("wifi_secrets.h")
#include "wifi_secrets.h"
#endif
#ifndef HOME_WIFI_SSID
#define HOME_WIFI_SSID ""
#define HOME_WIFI_PASS ""
#endif
#define WIFI_STA_TIMEOUT 12000
#ifndef OTA_PASS
#define OTA_PASS     "xexich123"   // mật khẩu nạp firmware qua Wi-Fi (đổi trong wifi_secrets.h)
#endif
#define MDNS_NAME    "xexich"
#define WIFI_SSID    "XeXich-CAM"
#define WIFI_PASS    "xexich123"   // ít nhất 8 ký tự
#define WIFI_CHANNEL 6
// Camera: FRAMESIZE_QVGA 320×240 (mượt), FRAMESIZE_VGA 640×480 (nét, giật hơn)
#define CAM_FRAME    FRAMESIZE_VGA   // 640×480: nét khi phóng lên màn điện thoại
#define CAM_QUALITY  10    // 4 = nét nhất … 63 = mờ nhất
#define CAM_VFLIP    0     // lật dọc nếu hình bị ngược
#define CAM_HMIRROR  0
#else
// ESP32 thường (DevKit V1 / WROOM-32). GPIO6–11 nối flash, 0/2/12/15 strapping → không dùng.
#define PIN_ENA  25  // PWM motor trái
#define PIN_IN1  26
#define PIN_IN2  27
#define PIN_IN3  18
#define PIN_IN4  19
#define PIN_ENB  4   // PWM motor phải
#define PIN_LED  2   // LED xanh trên bo DevKit
#define LED_ON   HIGH
#define PIN_BAT  34  // ADC1 (chỉ vào), ADC2 không dùng được khi bật sóng
#endif

// Đảo chiều nếu motor quay ngược khi lắp
#ifndef INVERT_LEFT
#define INVERT_LEFT   false
#endif
#ifndef INVERT_RIGHT
#define INVERT_RIGHT  false
#endif

// ---- PWM ----
#define PWM_FREQ   1000   // Hz — L298N chạy tốt ở 1–2 kHz
#define PWM_BITS   8      // duty 0..255
#define PWM_MIN    90     // duty nhỏ nhất làm motor TT nhúc nhích dưới tải xích (chỉnh sau khi thử)

// ---- Đo pin (2 × 18650 nối tiếp, 6.0–8.4 V) ----
// Mạch chia áp: pin (+) sau công tắc → R1 → GPIO1 → R2 → GND. Điền số ĐO THỰC TẾ (cùng đơn vị, chỉ tỉ lệ quan trọng).
// Đang lắp: R1 = 4.7k nối tiếp 2.1k (6.8k), R2 = 2.1k → 8.4 V ra 1.98 V (trong vùng ADC chính xác).
// Khuyên dùng: tỉ lệ R1 ≈ 3 × R2, vd 100k/33k, 10k/3.3k, 6.8k/2.2k → 8.4 V ra ~2.05 V.
// Chưa lắp mạch chia thì chân đọc ~0 V → giao diện ghi "--" và không giới hạn tốc độ.
#define BAT_R1         6.8f    // kΩ (4.7k + 2.1k nối tiếp; đo cả cụm điền số thật)
#define BAT_R2         2.1f    // kΩ
#define BAT_CAL        1.00f   // hệ số hiệu chỉnh: đo pin bằng đồng hồ, đặt = V_thật / V_xe_báo
#define BAT_LOW_MV     6800    // 3.4 V/cell: cảnh báo trên giao diện
#define BAT_CRIT_MV    6400    // 3.2 V/cell: giới hạn tốc độ để bảo vệ pin
#define BAT_CRIT_MAXPCT 50     // tốc độ tối đa khi pin cạn (%)

// ---- An toàn ----
#define FAILSAFE_MS   500   // mất lệnh quá thời gian này → dừng
#define RAMP_STEP     12    // thay đổi duty tối đa mỗi chu kỳ 10 ms (khởi động mềm, đỡ sụt áp)
