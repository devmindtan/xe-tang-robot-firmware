# xe-tang-robot-firmware

Firmware + giao diện điện thoại cho xe xích robot.
**Thiết kế 3D (khung, xích, vị trí lắp mạch):** repo `forma-designs`, thư mục
[`products/xe-tang-robot`](https://github.com/devmindtan/forma-designs/tree/main/products/xe-tang-robot)
— bản thiết kế tương ứng: **v1.0.0**.

## Phần cứng
ESP32-C3 Super Mini · L298N · 2 motor TT vàng 1:48 · hộp pin 2 × 18650 (7.4 V).

## Đấu dây
Sơ đồ đầy đủ + checklist: [`docs/so-do-mach.md`](docs/so-do-mach.md).

| L298N | ESP32-C3 | Ghi chú |
|---|---|---|
| ENA | GPIO3 | **bỏ jumper ENA** — PWM motor trái |
| IN1 / IN2 | GPIO4 / GPIO5 | chiều motor trái |
| IN3 / IN4 | GPIO6 / GPIO7 | chiều motor phải |
| ENB | GPIO10 | **bỏ jumper ENB** — PWM motor phải |
| +5V (ra) | 5V | giữ jumper 5V-EN trên L298N; **rút dây này khi cắm USB nạp code** |
| GND | GND | chung mass bắt buộc |
| +12V | pin + (qua công tắc) | 7.4 V |

**Đo pin (tuỳ chọn):** pin (+) → R1 → **GPIO1** → R2 → GND (đang lắp R1 = 4.7k + 2.1k nối tiếp, R2 = 2.1k; tỉ lệ R1 ≈ 3 × R2, điền số đo vào `BAT_R1`/`BAT_R2`). Giao diện hiện % + điện áp;
< 6.8 V cảnh báo vàng, < 6.4 V đỏ và xe giới hạn tốc độ 50 %. Chưa lắp thì hiện "--".
Sai số: đo pin bằng đồng hồ, đặt `BAT_CAL = V_thật / V_xe_báo` trong `config.h`.

OUT1/OUT2 → motor trái, OUT3/OUT4 → motor phải. Quay ngược thì đảo `INVERT_*` trong `config.h`.
Tránh GPIO2/8/9 (chân strapping), 18/19 (USB), 20/21 (UART).

## Nạp code
```sh
make setup     # lần đầu: core esp32 (≥ 4.0, có sẵn thư viện BLE)
make upload    # biên dịch, nạp (PORT=/dev/ttyACM0)
make monitor   # xem log mạch (115200): khởi động, Wi-Fi, web, lệnh lái, an toàn, nhịp 5 s
make preview   # xem trước giao diện không cần xe: http://localhost:8000
```
Nạp lần đầu không nhận cổng: giữ BOOT, nhấn RESET, thả BOOT.
Linux cần quyền cổng serial: `sudo usermod -aG dialout $USER` rồi đăng nhập lại.

## ESP32-CAM: nạp và xem log qua Wi-Fi (không cần cắm dây)

**Lần đầu** phải nạp bằng dây một lần (đổi sang phân vùng có OTA): `make upload BOARD=cam` (IO0 nối GND → RST → nạp → bỏ dây IO0 → RST).
Từ lần sau, xe chỉ cần bật và vào cùng Wi-Fi nhà với máy tính:

```
make ota BOARD=cam                          # biên dịch + nạp qua Wi-Fi (xexich.local)
make ota BOARD=cam OTA_HOST=192.168.1.151   # nếu máy không phân giải được .local
make log BOARD=cam                          # xem log (hoặc mở http://xexich.local/log trên điện thoại)
```

- Đang nạp OTA, xe tự **khoá động cơ** và ngắt video; nạp xong tự khởi động lại.
- Mật khẩu OTA mặc định `xexich123` — đổi bằng `#define OTA_PASS "..."` trong `wifi_secrets.h` và `make ota OTA_PASS=...`.
- Đầu log có dòng **"Lý do khởi động lần này"**: `SỤT ÁP` nghĩa là pin yếu / motor kéo làm sập nguồn (video mất là do xe khởi động lại).

## Điều khiển (Bluetooth LE)
Điện thoại giữ Wi-Fi/4G bình thường; xe nói chuyện qua Bluetooth.
1. Bật Bluetooth + Vị trí (Android cần Vị trí để quét BLE).
2. Mở **https://devmindtan.github.io/xe-tang-robot-firmware/** bằng **Chrome Android**
   (iPhone: Safari không có Web Bluetooth — dùng app *Bluefy*). Nên *Thêm vào màn hình chính*.
3. Bấm **🔗 Kết nối xe** → chọn **XeXich-Robot** trong danh sách. Không cần ghép đôi trong Cài đặt.
   Mất sóng thì trang tự kết nối lại; lần sau mở trang, Chrome tự nối với xe đã cho phép.
4. Bấm **⛶ Toàn màn hình**, xoay ngang.
5. **Cần rời 2 bên:** ngón cái trái lái xích trái, ngón cái phải lái xích phải (đa điểm chạm). Thả tay → bên đó về 0.
6. **Bù lệch** (−20..+20 %): motor TT không có encoder nên 2 bên quay không đều. Đẩy 2 cần bằng nhau; xe lệch
   sang trái → kéo bù lệch về **+** (giảm xích phải), lệch phải → **−**. Lưu trên điện thoại; bấm đúp để về 0.
7. Nút **DỪNG** to ở giữa, thanh giới hạn tốc độ. Nút kết nối ở góc trái kiêm đèn trạng thái (đỏ: chưa nối, vàng nháy: đang nối, xanh: đã nối; bấm khi đang nối để ngắt).

An toàn: mất lệnh 500 ms (mất Bluetooth, khoá màn hình) → xe tự dừng; tăng/giảm tốc mềm, đổi chiều qua 0.

## Cấu trúc
- `firmware/xe_xich/` — sketch Arduino (`config.h` chân, UUID BLE, thông số)
- `ui/index.html` — giao diện điện thoại; push lên `main` là GitHub Actions tự đăng lên Pages

Giao thức BLE: ghi `d <trái> <phải>` (−100..100, 20 lần/s) hoặc `s` (dừng) vào đặc tính CMD; xe notify `t <ms> <duty_trái> <duty_phải> <pin_mV> <rssi_dBm>` mỗi giây (giao diện hiện pin + vạch sóng) qua TEL (UUID trong `config.h`).

## Cần chỉnh khi thử thật
- `PWM_MIN` (mặc định 90/255): duty nhỏ nhất xe bắt đầu bò với xích.
- L298N sụt ~2 V: motor nhận ~5.4 V từ pin 7.4 V — đủ cho TT (3–6 V).

## Dùng ESP32 thường (DevKit V1 / WROOM-32) thay cho C3

ESP32 thường không dùng được GPIO 3–10 như C3 (GPIO6–11 nối flash), nên firmware tự đổi chân khi build cho bo này:

| L298N | ESP32 C3 | ESP32 thường |
|---|---|---|
| ENA (PWM trái) | 3 | 25 |
| IN1 | 4 | 26 |
| IN2 | 5 | 27 |
| IN3 | 6 | 18 |
| IN4 | 7 | 19 |
| ENB (PWM phải) | 10 | 4 |
| Đo pin (giữa chia áp) | 1 | 34 |
| Nguồn: L298N +5V → | 5V | VIN |

Nạp: `make upload BOARD=esp32` (cổng mặc định `/dev/ttyUSB0`), xem log: `make monitor BOARD=esp32`.
Trên ESP32 thường, sóng BLE chỉ là số đo lúc mới kết nối (không cập nhật liên tục như C3).

## App Android (APK)

Thay cho trang web — cùng giao thức (WebSocket `/ws` + video MJPEG cổng 81), nhưng tự đọc video từng khung nên không phụ thuộc Chrome (không bị tab ngủ, tự mở lại hình sau 2,5 s mất byte).

- Build: `make apk` → `app-android/build/xe-xich.apk` (chỉ cần Android SDK build-tools 35, không cần Gradle).
- Cài: chép APK sang điện thoại, mở và cho phép "cài từ nguồn không rõ".
- Tìm xe tự động: mDNS `_forma._tcp` trên Wi-Fi nhà → IP đã lưu → `192.168.4.1` (Wi-Fi riêng `XeXich-CAM`). Chạm ô trạng thái góc trái để nhập IP tay.
- Điều khiển: 2 cần dọc (mỗi cần một ngón, thả tay về 0), nút Đèn / Khoá trên thanh trên, thanh Tốc độ và Bù lệch ở dưới (giữ lâu chữ "Bù lệch" để về 0).

Lưu ý: app không sửa được lỗi phần cứng camera — log `thử chụp KHÔNG ra hình` là cáp/nguồn camera.
