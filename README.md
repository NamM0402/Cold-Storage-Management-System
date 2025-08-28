# Cold-Storage-Management-System
## Thành phần phần cứng
- Cảm biến nhiệt độ (DS18B20) qua chân GPIO 4.
- Cảm biến khí gas (MQ2) qua chân GPIO 34.
- Cảm biến độ ẩm (DHT22) qua chân GPIO 2.
- Module Peltier qua chân GPIO 5.
- Quạt qua chân GPIO 18.
- Buzzer qua chân GPIO 23.
- Module SIM qua chân TX (16), RX (17), PWRKEY (19).
- Bàn phím keypad 4x5 qua chân GPIO (13, 12, 14, 27, 26, 15, 32, 33, 25).
- Màn hình LCD I2C qua giao thức I2C.

## Chức năng chính
- **Giám sát môi trường**: Đo và hiển thị nhiệt độ, độ ẩm, nồng độ khí gas theo thời gian thực với bộ lọc trung bình.
- **Điều khiển nhiệt độ**: Điều chỉnh bằng module Peltier với các giai đoạn dựa trên chênh lệch và xu hướng nhiệt độ; cài đặt ngưỡng qua bàn phím hoặc web.
- **Chế độ vận hành**: 
  - Quan sát (5 phút) để xác định ổn định.
  - Ổn định (±8°C so với setpoint).
- **Cảnh báo**: 
  - Buzzer và SMS khi nhiệt độ vượt ±8°C, khí gas > 1400, độ ẩm > 80%, hoặc không đạt setpoint.
- **Giao diện điều khiển**: 
  - Bàn phím: Bật/tắt, điều chỉnh ngưỡng, quạt, Peltier.
  - Web server (ESP32): Hiển thị dữ liệu, điều khiển qua IP cục bộ.
  - Blynk: Đồng bộ và điều khiển từ xa.
- **Kết nối mạng**: Wi-Fi với tự động tái kết nối.

## Công nghệ sử dụng
- Phần cứng: ESP32, cảm biến, module.
- Thư viện: Blynk, Keypad, OneWire, DallasTemperature, hd44780_I2Cexp, DHT, AsyncWebServer.
- Giao thức: I2C, UART, Wi-Fi.
- Quản lý tác vụ: FreeRTOS.

## Lưu ý cài đặt
- Cấu hình Wi-Fi với SSID "iphone Nam" và mật khẩu "123456789".
- Thay đổi `BLYNK_AUTH_TOKEN` trong mã nguồn.
- Đảm bảo số điện thoại nhận SMS ("+84356750153") phù hợp.

## Tác giả
<<<<<<< HEAD
- TranNamM0402)
- GitHub: [https://github.com/NamM0402/Cold-Storage-Management-System](https://github.com/NamM0402/Cold-Storage-Management-System)
=======
-  Nam (NamM0402)

>>>>>>> 57e68f00d40cabbf38bb55ee795f018c0009ed33
