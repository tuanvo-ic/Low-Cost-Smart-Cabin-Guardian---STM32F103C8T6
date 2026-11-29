# Linh kiện cho bản PA6 TIM3 / PB9 cảm biến cửa sau

| Linh kiện | Số lượng | Kết nối |
|---|---:|---|
| STM32F103C8T6 Blue Pill | 1 | Vi điều khiển |
| Nút nhấn nối GND | 3 | PA2 LOCK/UNLOCK, PA4 máy ON/OFF, PA5 xác nhận đã kiểm tra ghế sau |
| IR phát hiện vật | 2 | PB0 ghế lái, PB4 ghế sau |
| PIR | 1 | PB1 ghế sau |
| Công tắc cửa sau (hành trình/reed) | 1 | PB9; NO nối GND khi cửa đóng, HIGH = cửa mở; chỉnh `DOOR_OPEN_LEVEL` nếu ngược |
| DS18B20 và DHT11 | Mỗi loại 1 | PA0 nhiệt ghế, PA7 nhiệt cabin |
| Servo chốt mô hình | 1 | PA6 TIM3_CH1 (chân tín hiệu); nguồn riêng, GND chung |
| LCD 1602 và PCF8574 | 1 | PB6 SCL, PB7 SDA |
| LED và trở hạn dòng | 3 | PB12 xanh, PB13 vàng, PB14 đỏ |
| Còi và tầng kích phù hợp | 1 | PB15 |
| USB–UART 3,3 V | 1 | PA9 TX, PA10 RX, 115200 8N1 |
| Module Bluetooth HC-06 | 1 | PB10 TX → RXD, PB11 RX ← TXD, 9600 8N1 |
| ST-Link | 1 | Cụm SWD 4 chân riêng trên Blue Pill |
| Trở kéo DATA lên 3,3 V | 2 | DS18B20 4,7 kΩ, DHT11 theo module |

Xem [README.md](README.md) để đấu nối, cấu hình mức cảm biến cửa, mốc thử và kịch bản demo. PA5 là nút xác nhận ghế sau (không phải ACK cảnh báo). HC-06 chỉ dùng để gửi thông báo cảnh báo mức 1 tới điện thoại.
