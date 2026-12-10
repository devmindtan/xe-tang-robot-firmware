# banh-xich-robot-firmware

Firmware + giao diện điện thoại cho xe xích robot.
**Thiết kế 3D (khung, xích, vị trí lắp mạch):** repo `forma-designs`, thư mục
[`products/banh-xich-robot`](https://github.com/devmindtan/forma-designs/tree/main/products/banh-xich-robot)
— bản thiết kế tương ứng: **nháp v0.7**.

## Phần cứng
ESP32-C3 Super Mini · L298N · 2 motor TT vàng 1:48 · hộp pin 2 × 18650 (7.4 V).

## Đấu dây
| L298N | ESP32-C3 | Ghi chú |
|---|---|---|
| ENA | GPIO3 | **bỏ jumper ENA** — PWM motor trái |
| IN1 / IN2 | GPIO4 / GPIO5 | chiều motor trái |
| IN3 / IN4 | GPIO6 / GPIO7 | chiều motor phải |
| ENB | GPIO10 | **bỏ jumper ENB** — PWM motor phải |
| +5V (ra) | 5V | giữ jumper 5V-EN trên L298N; **rút dây này khi cắm USB nạp code** |
| GND | GND | chung mass bắt buộc |
| +12V | pin + (qua công tắc) | 7.4 V |

OUT1/OUT2 → motor trái, OUT3/OUT4 → motor phải. Quay ngược thì đảo `INVERT_*` trong `config.h`.
Tránh GPIO2/8/9 (chân strapping), 18/19 (USB), 20/21 (UART).

## Nạp code
```sh
make setup     # lần đầu: core esp32 + thư viện WebSockets
make upload    # sinh ui_html.h, biên dịch, nạp (PORT=/dev/ttyACM0)
make monitor
```
Nạp lần đầu không nhận cổng: giữ BOOT, nhấn RESET, thả BOOT.
Linux cần quyền cổng serial: `sudo usermod -aG dialout $USER` rồi đăng nhập lại.

## Điều khiển
1. Điện thoại vào Wi-Fi **XeXich-Robot** (mật khẩu trong `config.h`).
2. Mở `http://192.168.4.1` — không cần cài app.
3. Hai chế độ: **cần lái** (1 tay, trộn tiến/rẽ) và **2 xích** (2 thanh trượt). Nút DỪNG, thanh giới hạn tốc độ.

An toàn: mất lệnh 500 ms (rớt Wi-Fi, khoá màn hình) → xe tự dừng; tăng/giảm tốc mềm, đổi chiều qua 0.

## Cấu trúc
- `firmware/xe_xich/` — sketch Arduino (`config.h` chân/thông số, `ui_html.h` tự sinh)
- `ui/index.html` — giao diện điện thoại (sửa ở đây, rồi `make ui`)
- `tools/embed_ui.py` — nhúng HTML vào firmware

Giao thức WebSocket cổng 81: `d <trái> <phải>` (−100..100, 20 lần/s), `s` = dừng; xe gửi `t <ms> <số_client>` mỗi giây.

## Cần chỉnh khi thử thật
- `PWM_MIN` (mặc định 90/255): duty nhỏ nhất xe bắt đầu bò với xích.
- L298N sụt ~2 V: motor nhận ~5.4 V từ pin 7.4 V — đủ cho TT (3–6 V).
