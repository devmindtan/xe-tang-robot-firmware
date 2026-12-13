# Sơ đồ mạch xe tăng robot

ESP32-C3 → L298N → 2 motor TT, nguồn pin 2 × 18650 (7.4 V). Chân khớp `firmware/xe_xich/config.h`.


![Sơ đồ đấu dây](so-do-mach.svg)

## Linh kiện
| Linh kiện | SL | Vai trò |
|---|---|---|
| ESP32-C3 Super Mini | 1 | Bluetooth, PWM điều tốc, đo pin |
| Mạch L298N | 1 | Cầu H kép: đảo chiều + cấp dòng 2 motor; ổn áp 5 V trên bo |
| Motor TT vàng 1:48 | 2 | Kéo xích trái / phải |
| Pin 18650 + hộp 2 cell nối tiếp | 2 | 7.4 V danh định (6.0–8.4 V) |
| Công tắc gạt | 1 | Ngắt dây dương pin |
| Điện trở R1 = 4.7 kΩ nối tiếp 2.1 kΩ, R2 = 2.1 kΩ (tỉ lệ ~3:1) | 1 + 2 | Chia áp đo pin vào GPIO1 (tuỳ chọn) |
| Tụ 100–470 µF 10 V | 1 | Lọc 5 V cho ESP32 (khuyên dùng) |

## Bảng đấu dây
| ESP32-C3 | L298N / đích | Chức năng |
|---|---|---|
| GPIO3 | ENA | PWM tốc độ motor trái |
| GPIO4 | IN1 | Chiều motor trái |
| GPIO5 | IN2 | Chiều motor trái |
| GPIO6 | IN3 | Chiều motor phải |
| GPIO7 | IN4 | Chiều motor phải |
| GPIO10 | ENB | PWM tốc độ motor phải |
| 5V | +5V | Nhận 5 V từ ổn áp L298N |
| GND | GND | Mass chung (bắt buộc) |
| GPIO1 | giữa R1 (4.7k + 2.1k) và R2 2.1k | Đo điện áp pin (tuỳ chọn) |
| — | OUT1 / OUT2 → motor trái | |
| — | OUT3 / OUT4 → motor phải | |
| — | +12V ← pin (+) qua công tắc | Nguồn 7.4 V |

## Nguồn điện
1. Pin (+) → công tắc → **+12V** L298N; pin (−) → **GND** L298N.
2. **Giữ jumper 5V-EN**: cọc +5V của L298N thành ngõ ra 5 V.
3. +5V L298N → 5V ESP32; GND L298N → GND ESP32.
4. Tụ 100–470 µF sát chân 5V–GND của ESP32 (chân dài vào 5V): đỡ sụt áp khi motor khởi động.
5. Đo pin: pin (+) sau công tắc → 4.7 kΩ → 2.1 kΩ → GPIO1 → 2.1 kΩ → GND (8.4 V → 1.98 V ở GPIO1; số R1/R2 đo thực tế điền vào `config.h`).

L298N sụt ~2 V: motor nhận ~5.4 V, đủ cho motor TT (3–6 V).
**Khi nạp code qua USB:** rút dây +5V giữa L298N và ESP32, hoặc tắt công tắc pin.

## Kiểm tra trước khi cấp điện
- [ ] + pin và GND không chạm nhau (đồng hồ không kêu).
- [ ] Đã **bỏ 2 jumper ENA/ENB** (không thì motor luôn chạy hết tốc).
- [ ] Jumper 5V-EN **vẫn cắm**.
- [ ] Không dùng GPIO2/8/9, 18/19, 20/21.
- [ ] Lần đầu bật: kê xe cao, xích không chạm đất; log hiện `BLE sẵn sàng`.
- [ ] Kéo cần trái lên → xích trái chạy tới; ngược thì đặt `INVERT_LEFT true` (bên phải `INVERT_RIGHT`) hoặc đảo 2 dây motor.

Không xả pin dưới 6.0 V (3.0 V/cell). Khi đã lắp mạch đo pin, xe tự giới hạn tốc độ dưới 6.4 V.
Vị trí lắp mạch trên thân xe: repo `forma-designs`, `products/xe-tang-robot`.

## Nối dây khi dùng ESP32 thường (DevKit V1 / WROOM-32)

Firmware build bằng `make upload BOARD=esp32` sẽ dùng các chân dưới đây (khác với C3).

| Từ | Đến chân ESP32 thường |
|---|---|
| L298N ENA (đã rút jumper) | D25 |
| L298N IN1 | D26 |
| L298N IN2 | D27 |
| L298N IN3 | D18 |
| L298N IN4 | D19 |
| L298N ENB (đã rút jumper) | D4 |
| L298N +5V (giữ jumper 5V-EN) | VIN |
| L298N GND | GND |
| Điểm giữa mạch chia áp (giữa 2.1k trên và 2.1k dưới) | D34 |

Motor, pin, công tắc và mạch chia áp nối giống hệt sơ đồ C3, chỉ đổi đầu dây sang ESP32.
Không cắm dây vào D6–D11 (CMD, CLK, SD0–SD3: chân flash) và tránh D0, D2, D12, D15 (chân khởi động).

## Nối dây khi dùng ESP32-CAM (AI Thinker) — Wi-Fi + camera

ESP32-CAM không dùng Bluetooth: xe **tự phát Wi-Fi** `XeXich-CAM` (mật khẩu `xexich123`).
Điện thoại vào Wi-Fi đó rồi mở **http://192.168.4.1**: video camera ở giữa, 2 cần lái hai bên, nút 🔦 bật tắt đèn.
**Hai cách kết nối Wi-Fi:**

| Cách | Làm gì | Mở trang |
|---|---|---|
| 1. Wi-Fi xe tự phát (mặc định, luôn có) | điện thoại vào `XeXich-CAM` | http://192.168.4.1 |
| 2. Xe vào Wi-Fi nhà | chép `firmware/xe_xich/wifi_secrets.example.h` thành `wifi_secrets.h`, điền tên + mật khẩu, nạp lại | http://xexich.local hoặc IP in ở log (`make monitor BOARD=cam`) |

Cách 2 không vào được mạng nhà trong 12 giây thì xe tự quay về cách 1. Khi đang ở cách 2, Wi-Fi `XeXich-CAM` vẫn phát song song.
`wifi_secrets.h` không lên git (repo công khai).

Đèn flash tự bật khi xe khởi động Wi-Fi (độ sáng `FLASH_AUTO_PCT` trong `config.h`).

![Sơ đồ ESP32-CAM](so-do-mach-cam.svg)

Nạp bằng `make upload BOARD=cam` (USB-TTL: TX→U0R, RX→U0T, 5V, GND; nối IO0–GND rồi bấm RST khi nạp). **Tắt pin khi nạp.**

| Từ | Đến chân ESP32-CAM |
|---|---|
| L298N ENA (đã rút jumper) | IO12 |
| L298N IN1 | IO15 |
| L298N IN2 | IO14 |
| L298N IN3 | IO13 |
| L298N IN4 | U0R (GPIO3) — cắm chung với dây TX của USB-TTL khi nạp |
| L298N ENB (đã rút jumper) | IO2 |
| L298N +5V (giữ jumper 5V-EN) | 5V |
| L298N GND | GND |

Nguồn và các chân để trống:

| Dây / chân | Nối vào |
|---|---|
| Pin (+) → công tắc | L298N +12V |
| Pin (−) | L298N GND (chung ốc với dây GND sang CAM) |
| Motor trái | L298N OUT3 / OUT4 |
| Motor phải | L298N OUT1 / OUT2 |
| U0T (GPIO1) | **để trống** — đường log khi nạp, không dùng đo pin |
| IO16 | **để trống** — PSRAM của camera |
| IO4 | không cắm — đèn flash trên bo |
| Điện trở chia áp đo pin | **không cần lắp** trên bản CAM |

- IO16 để trống: camera cần nó cho bộ nhớ PSRAM.
- **Không đo pin**: mọi chân đo điện áp còn trống (2, 4, 12–15) là ADC2, bị Wi-Fi chiếm. Muốn đo pin cần thêm module I2C (INA219/ADS1115).
- ENA/ENB ở IO12/IO2 vì hai chân này ở mức thấp lúc khởi động → bánh không tự quay khi bật công tắc.
- Nếu nạp lỗi khi đã cắm dây: tắt pin, rút tạm dây IO2 và IO12 rồi nạp lại.
