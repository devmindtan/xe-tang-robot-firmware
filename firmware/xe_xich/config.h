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
// Tránh chân strapping GPIO2/8/9 và GPIO20/21 (UART), GPIO18/19 (USB).
// Bỏ jumper ENA/ENB trên L298N để PWM điều tốc.
#define PIN_ENA  3   // PWM motor trái
#define PIN_IN1  4
#define PIN_IN2  5
#define PIN_IN3  6
#define PIN_IN4  7
#define PIN_ENB  10  // PWM motor phải

#define PIN_LED  8   // LED xanh trên bo (mức thấp = sáng)

// Đảo chiều nếu motor quay ngược khi lắp
#define INVERT_LEFT   false
#define INVERT_RIGHT  false

// ---- PWM ----
#define PWM_FREQ   1000   // Hz — L298N chạy tốt ở 1–2 kHz
#define PWM_BITS   8      // duty 0..255
#define PWM_MIN    90     // duty nhỏ nhất làm motor TT nhúc nhích dưới tải xích (chỉnh sau khi thử)

// ---- Đo pin (2 × 18650 nối tiếp, 6.0–8.4 V) ----
// Mạch chia áp: pin (+) sau công tắc → R1 → GPIO1 → R2 → GND. Điền số ĐO THỰC TẾ (cùng đơn vị, chỉ tỉ lệ quan trọng).
// Đang lắp: R1 = 4.7k nối tiếp 2.1k (6.8k), R2 = 2.1k → 8.4 V ra 1.98 V (trong vùng ADC chính xác).
// Khuyên dùng: tỉ lệ R1 ≈ 3 × R2, vd 100k/33k, 10k/3.3k, 6.8k/2.2k → 8.4 V ra ~2.05 V.
// Chưa lắp mạch chia thì chân đọc ~0 V → giao diện ghi "--" và không giới hạn tốc độ.
#define PIN_BAT        1
#define BAT_R1         6.8f    // kΩ (4.7k + 2.1k nối tiếp; đo cả cụm điền số thật)
#define BAT_R2         2.1f    // kΩ
#define BAT_CAL        1.00f   // hệ số hiệu chỉnh: đo pin bằng đồng hồ, đặt = V_thật / V_xe_báo
#define BAT_LOW_MV     6800    // 3.4 V/cell: cảnh báo trên giao diện
#define BAT_CRIT_MV    6400    // 3.2 V/cell: giới hạn tốc độ để bảo vệ pin
#define BAT_CRIT_MAXPCT 50     // tốc độ tối đa khi pin cạn (%)

// ---- An toàn ----
#define FAILSAFE_MS   500   // mất lệnh quá thời gian này → dừng
#define RAMP_STEP     12    // thay đổi duty tối đa mỗi chu kỳ 10 ms (khởi động mềm, đỡ sụt áp)
