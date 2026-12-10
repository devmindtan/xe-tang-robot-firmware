# xe-tang-robot-firmware

Firmware + giao diện điện thoại cho xe xích robot.
**Thiết kế 3D (khung, xích, vị trí lắp mạch):** repo `forma-designs`, thư mục
[`products/xe-tang-robot`](https://github.com/devmindtan/forma-designs/tree/main/products/xe-tang-robot)
— bản thiết kế tương ứng: **v1.0.0**.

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
make monitor   # xem log mạch (115200): khởi động, Wi-Fi, web, lệnh lái, an toàn, nhịp 5 s
make preview   # xem trước giao diện không cần xe: http://localhost:8000
```
Nạp lần đầu không nhận cổng: giữ BOOT, nhấn RESET, thả BOOT.
Linux cần quyền cổng serial: `sudo usermod -aG dialout $USER` rồi đăng nhập lại.

## Điều khiển
1. Điện thoại vào Wi-Fi **XeXich-Robot** (mật khẩu trong `config.h`).
2. Mở `http://192.168.4.1` — không cần cài app.
3. Bấm **⛶ Toàn màn hình**, xoay ngang (Android tự khoá ngang; iPhone: Chia sẻ → *Thêm vào MH chính* để mở không thanh địa chỉ).
4. **Cần rời 2 bên:** ngón cái trái lái xích trái, ngón cái phải lái xích phải (đa điểm chạm). Thả tay → bên đó về 0.
5. **Bù lệch** (−20..+20 %): motor TT không có encoder nên 2 bên quay không đều. Đẩy 2 cần bằng nhau; xe lệch
   sang trái → kéo bù lệch về **+** (giảm xích phải), lệch phải → **−**. Lưu lại trên điện thoại; bấm đúp để về 0.
6. **Liên kết 2 bên:** một cần điều khiển cả hai xích (đi thẳng bằng 1 tay, vẫn có bù lệch). Nút DỪNG, giới hạn tốc độ.

An toàn: mất lệnh 500 ms (rớt Wi-Fi, khoá màn hình) → xe tự dừng; tăng/giảm tốc mềm, đổi chiều qua 0.

## Cấu trúc
- `firmware/xe_xich/` — sketch Arduino (`config.h` chân/thông số, `ui_html.h` tự sinh)
- `ui/index.html` — giao diện điện thoại (sửa ở đây, rồi `make ui`)
- `tools/embed_ui.py` — nhúng HTML vào firmware

Giao thức WebSocket cổng 81: `d <trái> <phải>` (−100..100, 20 lần/s), `s` = dừng; xe gửi `t <ms> <số_client>` mỗi giây.

## Cần chỉnh khi thử thật
- `PWM_MIN` (mặc định 90/255): duty nhỏ nhất xe bắt đầu bò với xích.
- L298N sụt ~2 V: motor nhận ~5.4 V từ pin 7.4 V — đủ cho TT (3–6 V).
