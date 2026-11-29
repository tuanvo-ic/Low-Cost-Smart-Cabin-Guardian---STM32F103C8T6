# Giám sát khoang xe – STM32F103C8T6

Firmware giám sát ghế sau trên Blue Pill. Thiết kế mới dùng **PA2 làm nút LOCK/UNLOCK duy nhất**, **PA5 là nút xác nhận đã kiểm tra ghế sau (chỉ xác nhận, không đụng tới khóa xe)**, **PB9 làm cảm biến cửa sau**, không còn Hall và không còn trạng thái `WAIT_MAGNET`.

## Sơ đồ chân

| Chân | Chức năng | Cấu hình |
|---|---|---|
| PA0 | DATA DS18B20 đo nhiệt ghế | Open drain, trở kéo ngoài 4,7 kΩ lên 3,3 V |
| PA2 | Nút LOCK/UNLOCK (toggle) | Input pull up, nhấn nối GND |
| PA4 | Nút ENGINE ON/OFF | Input pull up, nhấn nối GND |
| PA5 | Nút xác nhận đã kiểm tra ghế sau | Input pull up, nhấn nối GND |
| PA6 | Servo chốt cửa (chân tín hiệu) | TIM3_CH1 PWM 50 Hz |
| PA7 | DATA DHT11 đo nhiệt môi trường | Open drain, trở kéo lên 3,3 V |
| PA9 / PA10 | USART1 TX / RX | USB–UART 115200, 8N1, log |
| PB0 | IR1 – ghế tài xế | Input pull up, LOW = thấy vật |
| PB1 | PIR – ghế sau | Input pull down, HIGH = chuyển động |
| PB4 | IR2 – ghế sau | Input pull up, LOW = thấy vật |
| PB6 / PB7 | LCD 16×2 I²C SCL / SDA | I2C1, 100 kHz |
| PB9 | Công tắc cửa sau (hành trình/reed) | Input pull up; mặc định HIGH = cửa mở |
| PB10 / PB11 | USART3 TX / RX nối HC-06 (TX → RXD của HC-06, RX ← TXD của HC-06) | 9600, 8N1; chỉ dùng chiều gửi lên điện thoại |
| PB12 / PB13 / PB14 | LED xanh / vàng / đỏ | Output, HIGH = sáng |
| PB15 | Còi | Output, HIGH = bật |
| PC13 | LED heartbeat trên board | Output |

PA8 không còn được sử dụng (servo đã chuyển sang PA6/TIM3_CH1). PA5 là nút xác nhận duy nhất; PA2 không bao giờ xác nhận.

## Logic vận hành

### 1. ENGINE và LOCK/UNLOCK

- **Trình tự bắt buộc trước khi giám sát:** ENGINE ON → xe chạy một chu kỳ hành trình → ENGINE OFF → LOCK. Chỉ khi đủ trình tự đúng thứ tự này (cờ `SEQ=1` trong log UART) hệ thống mới bắt đầu giám sát và xét cảnh báo vật có nhiệt mức 1/2. Khi xe đang hoạt động (ENGINE ON) hoặc chưa LOCK sau ENGINE OFF, cảnh báo mức 1/2 **không thể** kích hoạt.
- Mỗi lần nhấn PA4 đổi ENGINE ON ↔ OFF.
  - **ENGINE ON:** bắt đầu chu kỳ hành trình mới, xóa cờ trình tự, tự UNLOCK nếu xe đang LOCK, dừng MONITORING và xóa cảnh báo đang giữ.
  - **ENGINE OFF:** hoàn tất chu kỳ (`trip_done`), nhưng chưa giám sát; phải nhấn LOCK sau đó.
- Nhấn PA2 (LOCK) khi ENGINE đang ON bị bỏ qua (có log `LOCK ignored`).
- Nhấn LOCK khi chưa có chu kỳ ENGINE ON → OFF: xe vẫn LOCK nhưng **không được arm**, không giám sát (log `NOT armed`).
- UNLOCK không xóa `trip_done`: LOCK lại sau đó (không cần chạy xe lại) sẽ arm lại. Chỉ ENGINE ON mới xóa `trip_done`. Sau khi MCU khởi động hoặc reset, chưa có chu kỳ nào nên phải ENGINE ON → OFF → LOCK mới giám sát.
- PA2 toggle thuần túy (không có ACK):
  - UNLOCK → nhấn → LOCK: bắt đầu cho phép giám sát.
  - LOCK → nhấn → UNLOCK: dừng giám sát và **xóa cảnh báo đang giữ**.
- PA5 không còn điều khiển servo và không đổi trạng thái LOCK (xem mục 1b). Servo chỉ được đặt về vị trí mở khi khởi động; mặc định LOCK/UNLOCK **không** làm servo chạy (`LOCK_DRIVES_SERVO = 0` trong `app_config.h`; đặt 1 nếu muốn PA2 đóng/nhả servo).
- Debounce 30 ms, phát hiện cạnh nhấn; giữ nút không tạo thêm sự kiện.

### 1b. Nhắc kiểm tra ghế sau cuối hành trình

- Điều kiện ghi nhận: (i) khi ENGINE đang **OFF**, cửa sau hoàn thành một chu kỳ **mở rồi đóng lại** (mở lại cửa thì chu kỳ và bằng chứng IR2 trước đó bị xóa làm lại); (ii) sau khi cửa đóng ổn định `DOOR_CLOSE_WAIT_MS` (5 giây), IR2 phát hiện vật ít nhất một lần, tính từ lúc đó cho tới khi nhấn ENGINE OFF (gồm cả phần OFF còn lại và toàn bộ hành trình ENGINE ON). Mở/đóng cửa lúc ENGINE ON không được tính. IR2 phát hiện trong 5 giây đầu sau khi đóng cửa không được tính. PIR và DS18B20 **không** tham gia điều kiện này. Mọi bằng chứng được xóa sau mỗi lần ENGINE OFF.
- Khi nhấn ENGINE OFF mà cả hai điều kiện đều đúng: còi bíp **3 lần** (150 ms bật / chu kỳ 300 ms), LCD hiện `Luu y kiem tra` / `ghe sau` (hai dòng vì câu đầy đủ dài hơn 16 ký tự). Nhắc nhở giữ đến khi nhấn PA5 hoặc ENGINE ON.
- Nhấn **PA5** (nút xác nhận đã kiểm tra ghế sau, debounce 30 ms): ghi nhận xác nhận, nhắc nhở tắt và bắt đầu bộ đếm **10 giây** (`HAL_GetTick()`, không chặn). Trong 10 giây này giám sát và mọi cảnh báo (mức 1, mức 2, nhiệt khoang) bị hoãn. Hết 10 giây hệ thống chạy lại theo logic hiện có (vẫn cần xe đã LOCK/arm, IR1 trống 2 giây, chờ cửa 5 giây, v.v.). PIR và DS18B20 chỉ tham gia giám sát sau thời gian chờ.
- PA5 **chỉ xác nhận**: không LOCK/UNLOCK, không arm, không di chuyển servo. Nhấn PA5 khi không có nhắc nhở (hoặc đang trong 10 giây hoãn) bị bỏ qua và chỉ ghi log `PA5 ignored`, không khởi động lại bộ đếm.
- PA2 **chỉ LOCK/UNLOCK**: LOCK không xác nhận và không khởi động bộ đếm 10 giây. Nếu LOCK khi nhắc nhở chưa được xác nhận thì giám sát chạy theo logic hiện có (nhắc nhở vẫn chờ PA5).
- ENGINE ON trong lúc đang hoãn sẽ hủy bộ đếm. PA2 UNLOCK vẫn giữ nguyên logic cũ, trong đó có hủy bộ đếm hoãn.

### 2. Điều kiện MONITORING

Chỉ bắt đầu giám sát khi đã hoàn thành trình tự ENGINE ON → ENGINE OFF → LOCK (`seq_armed`) và đồng thời:

1. ENGINE OFF.
2. Xe LOCK (nhấn sau ENGINE OFF).
3. IR1 không phát hiện người liên tục 2 giây.

Nếu IR1 còn thấy tài xế, monitoring không bắt đầu và không có cảnh báo ghế sau. Khi ENGINE ON, UNLOCK hoặc IR1 **liên tục thấy tài xế 1,5 giây**, monitoring dừng và toàn bộ bằng chứng IR2/PIR/nhiệt bị xóa. Xung nhiễu IR1 ngắn (50–200 ms) không đủ để dừng monitoring hay xóa cảnh báo; điều kiện vào monitoring vẫn dùng mốc IR1 trống 2 giây.

### 3. Cửa sau PB9 và bộ đếm 5 giây

- Cửa mở: xóa ngay bằng chứng IR2/PIR của chu kỳ trước và hủy bộ đếm chờ.
- Cửa đóng ổn định: bắt đầu đếm **5 giây**.
- Trong 5 giây: IR2 và PIR không được cộng điểm. `pir_prev` vẫn được cập nhật liên tục.
- Hết 5 giây:
  - IR2 phải phát hiện liên tục **3 giây** mới có điểm.
  - PIR chỉ có điểm khi có cạnh **LOW → HIGH** mới, sau warm-up 45 giây.
  - PIR đang HIGH từ trước phải xuống LOW rồi lên HIGH lại.
- Nếu MCU khởi động khi cửa đã đóng, firmware coi đó là sự kiện đóng và bắt đầu đếm 5 giây ngay.
- Warm-up PIR 45 giây tính từ lúc MCU khởi động, chạy **song song** với 5 giây chờ cửa, không cộng dồn.
- Việc lấy mẫu nhiệt độ chạy độc lập, không bị trì hoãn bởi bộ đếm cửa.
- Nếu cửa sau mở liên tục quá **60 giây** trong MONITORING: LCD dòng 2 hiện `CUA SAU MO LAU`, còi bíp ngắn 120 ms mỗi 10 giây, UART ghi một lần. Đây chỉ là nhắc nhở ưu tiên thấp, không cộng điểm IR2/PIR và không thay thế cảnh báo vật có nhiệt/nhiệt khoang.

Mức cửa mặc định trong `app_config.h`:

```c
#define DOOR_OPEN_LEVEL GPIO_PIN_SET     /* HIGH = cửa mở */
#define DOOR_GPIO_PULL   GPIO_PULLUP
```

Cách đấu mặc định: công tắc hành trình/reed loại thường mở (NO) nối PB9 xuống GND. Khi cửa đóng, tiếp điểm kín → PB9 = LOW. Khi cửa mở, tiếp điểm hở, pull-up kéo PB9 = HIGH. Nếu module thực tế có cực tính ngược, đo lại và chỉ đổi `DOOR_OPEN_LEVEL`.

### 4. Nhiệt độ

- DHT11 đo nhiệt khoang xe, DS18B20 đo nhiệt ghế.
- DHT11 chỉ kiểm tra checksum và độ ẩm `0..100 %`; nhiệt độ lấy `data[2]`. Các byte thập phân `data[1]/data[3]` khác 0 không còn bị loại.
- DS18B20 được gửi lệnh chuyển đổi trước; sau ít nhất 100 ms firmware mới đọc một read-slot để kiểm tra `done`. Đọc kết quả khi done hoặc khi quá timeout 1000 ms; quá timeout được ghi lỗi `ds18b20_error = 3`.
- Nếu CRC scratchpad sai, firmware đọc lại đúng một lần trước khi báo lỗi.
- Một cặp mẫu hợp lệ khi cả hai kênh đều hợp lệ. Cặp dùng cho nhánh vật có nhiệt khi `DS18B20 − DHT11 ≥ 3 °C`.
- Cần **3 cặp mới, hợp lệ, liên tiếp** để có điểm nhiệt. Mẫu lỗi, quá cũ hoặc chênh lệch thấp hơn ngưỡng xóa điểm và đếm lại.
- Việc lấy mẫu DHT11/DS18B20 tiếp tục khi cửa đang chờ, khi PIR hoạt động và khi cảnh báo nóng bị tạm ngừng.

> **Lưu ý sai số:** DHT11 có sai số khoảng ±2 °C, DS18B20 khoảng ±0,5 °C, trong khi ngưỡng chênh lệch là 3 °C. Vì vậy có thể báo giả khi ghế bị phơi nắng hoặc bỏ sót khi chênh lệch thực tế sát ngưỡng. Firmware giữ đúng đặc tả hiện tại (so trực tiếp nhiệt ghế với nhiệt khoang); nếu cần tăng độ ổn định, nên hiệu chuẩn bằng baseline tại thời điểm bắt đầu MONITORING. DHT11 chỉ đo đến khoảng 50 °C nên không phân biệt được 50 °C với nóng hơn.

### 5. Phát hiện vật có nhiệt

Điều kiện cảnh báo chính là:

```text
IR2 && (PIR || TEMP)
```

| Bằng chứng | Điều kiện |
|---|---|
| IR2 | Thấy vật liên tục 3 giây sau thời gian chờ cửa 5 giây |
| PIR | Cạnh LOW → HIGH mới, sau warm-up 45 giây và sau thời gian chờ cửa |
| TEMP | 3 cặp mẫu mới hợp lệ, `nhiệt ghế − nhiệt khoang ≥ 3 °C` |

- `IR2 + PIR` hoặc `IR2 + TEMP`: **cảnh báo mức 1**. Mức 1 **chỉ gửi thông báo Bluetooth tới điện thoại** (mục 6b), không bật LED đỏ, còi hay LCD cảnh báo.
- `IR2 + PIR + TEMP`: **cảnh báo mức 2**.
- Đang mức 1 mà xuất hiện thêm bằng chứng để đủ cả ba: nâng lên mức 2.
- Trong cùng một chu kỳ MONITORING, cảnh báo không tự hạ mức.
- Chỉ có `PIR + TEMP` mà không có IR2: không kích hoạt cảnh báo chính.
- Khi MONITORING kết thúc (UNLOCK, ENGINE ON hoặc IR1 thấy tài xế liên tục 1,5 giây), cảnh báo vật có nhiệt được xóa để chu kỳ mới bắt đầu sạch.
- PA2 chỉ là LOCK/UNLOCK; PA5 chỉ là nút xác nhận đã kiểm tra ghế sau (không phải ACK cảnh báo, không xóa cảnh báo).

### 6. Cảnh báo nhiệt độ khoang cao

Nhánh này độc lập với PIR/nhiệt ghế và nhánh vật nóng L1/L2, nhưng **vẫn cần điều kiện IR2**:

- Kích hoạt khi DHT11 có **3 mẫu liên tiếp ≥ 45 °C trong lúc IR2 có bằng chứng** (`ir_point`: IR2 phát hiện liên tục ≥ 3 giây, cửa đã đóng và hết 5 giây chờ). Mẫu nào không có IR2 hoặc < 45 °C thì bộ đếm 3 mẫu bắt đầu lại từ 0.
- Đã kích hoạt thì giữ chốt: IR2 chớp tắt không làm tắt cảnh báo.
- Xóa khi DHT11 **≤ 42 °C** (giữ trạng thái trong khoảng 42–45 °C), hoặc khi MONITORING kết thúc / UNLOCK.
- Chỉ đánh giá khi MONITORING và `driver_present=0` (IR1 chưa thấy tài xế đủ 1,5 giây).
- Khi IR1 thấy tài xế liên tục 1,5 giây hoặc MONITORING kết thúc, nhánh nóng tạm ngừng, bộ đếm 3 mẫu bị xóa. DHT11 vẫn được lấy mẫu; nhiễu IR1 ngắn không xóa cảnh báo.
- Khi MONITORING bắt đầu lại, chỉ 3 mẫu mới hợp lệ mới có thể kích hoạt lại.

### 6b. Bluetooth HC-06 (thông báo mức 1)

- Đấu nối: HC-06 VCC → 5 V (hoặc 3,3 V tùy module), GND chung; **HC-06 RXD ← PB10 (USART3_TX)**, HC-06 TXD → PB11 (USART3_RX, hiện chưa dùng). HC-06 mặc định 9600, 8N1, tên thường là `HC-06`, mã ghép đôi `1234` hoặc `0000`. Cấu hình baud là `BT_BAUD` trong `app_config.h`.
- Phía điện thoại: ghép đôi HC-06 rồi mở ứng dụng terminal Bluetooth cổ điển (SPP, ví dụ Serial Bluetooth Terminal) để nhận chữ.
- Nội dung: một dòng văn bản khi hệ thống **vào** mức 1, ví dụ `CANH BAO L1: co vat nong o ghe sau (IR2+PIR)` hoặc `(IR2+TEMP)`, kết thúc bằng `\r\n`. Mức 1 chỉ gửi một lần cho mỗi đợt cảnh báo (giữ nguyên hoặc nâng lên mức 2 không gửi lại mức 1). Sau khi cảnh báo bị xóa (UNLOCK, ENGINE ON, dừng giám sát) và mức 1 xảy ra lần nữa thì gửi lại.
- **L2** (`CANH BAO L2: vat nong o ghe sau (IR2+PIR+TEMP)`): gửi ngay khi vào mức 2, rồi **lặp lại mỗi 5 giây** (`BT_L2_REPEAT_MS`) cho đến khi cảnh báo bị xóa.
- **L3** (nhiệt khoang cao, `CANH BAO L3: nhiet do khoang cao 46.3C`, kèm nhiệt độ DHT11 hiện tại): gửi ngay khi vào L3, rồi **lặp lại mỗi 2 giây** (`BT_L3_REPEAT_MS`) cho đến khi L3 tắt.
- Mức càng cao tin càng dồn dập: L1 một lần, L2 mỗi 5 giây, L3 mỗi 2 giây. L2 và L3 vẫn giữ nguyên đầu ra tại chỗ (LED, còi, LCD) như cũ; Bluetooth chỉ thêm vào, không thay đổi logic cảnh báo.
- Mỗi tin gửi cũng được ghi trên UART1 (`BT sent: ...`). Gửi bằng `HAL_UART_Transmit` có timeout 100 ms, chặn khoảng 50 ms mỗi tin ở 9600 baud (L3 lặp mỗi 2 giây nên chiếm khoảng 2,5 % thời gian).

### 7. LCD, LED, còi và thứ tự ưu tiên

Hai nhánh cảnh báo có cờ trạng thái riêng. Hàm `outputs_update_alarm()` trong `outputs.c` là nơi duy nhất tổng hợp và điều khiển LED/còi; LCD dùng cùng một hàm phân giải ưu tiên.

Thứ tự ưu tiên đầu ra:

1. Cảnh báo nhiệt độ khoang cao.
2. Cảnh báo vật có nhiệt mức 2.
3. Cảnh báo vật có nhiệt mức 1: không có đầu ra tại chỗ (chỉ gửi Bluetooth), nên không nằm trong thứ tự ưu tiên LED/còi/LCD.
4. Cửa sau mở quá lâu (nhắc nhở, không phải cảnh báo vật có nhiệt).
5. Monitoring bình thường.

LCD dòng 1: `T=25.0C XE:OFF` (hoặc `T=--.-C` khi DHT11 lỗi). Thêm hậu tố `!S` khi `seat_valid=0` và `!D` khi `temp_valid=0`; nếu cả hai lỗi, dòng 1 tự rút gọn bỏ nhãn `XE:` để luôn không quá 16 ký tự, ví dụ `T=--.-C OFF!S!D`.

LCD dòng 2 (cảnh báo luôn ưu tiên cao nhất, rồi đến các trạng thái bên dưới theo thứ tự từ trên xuống):

| Điều kiện | LCD | Bộ đếm |
|---|---|---|
| Nhiệt độ khoang cao | Dòng 2 `NHIET DO CAO` | Không |
| Vật có nhiệt mức 2 | Dòng 2 `VAT NHIET MUC 2` | Không |
| Monitoring, cửa sau mở quá 60 giây | Dòng 2 `CUA SAU MO LAU` | Không |
| Đã nhấn PA5 xác nhận, đang hoãn 10 giây | Dòng 1 `Da xac nhan kiem`, dòng 2 `tra ghe sau` | Đếm ngược 10 → 00 |
| Cuối hành trình có nhắc nhở (chờ PA5) | Dòng 1 `Luu y kiem tra`, dòng 2 `ghe sau` | Không |
| Vừa hết 10 giây hoãn (hiện 3 giây) | Dòng 1 `Da het thoi gian`, dòng 2 `dung do` | Không |
| Vừa bắt đầu giám sát (hiện 3 giây) | Dòng 1 `Bat dau giam sat`, dòng 2 `va canh bao` | Không |
| Cửa sau đang mở | Dòng 2 `CUA SAU DA MO` | Không |
| Cửa sau vừa đóng, đang chờ ổn định | Dòng 2 `CUA DA DONG` | Đếm ngược 5 → 00 |
| Monitoring bình thường | Dòng 2 `DANG GIAM SAT` | Không |
| Còn lại | Dòng 2 `SAN SANG` | Không |

- **Bộ đếm giây:** 2 chữ số cố định ở cột 15–16 của dòng 2 (cột 14–15 theo chỉ số 0), chỉ hiện khi có bộ đếm đang chạy; các trạng thái khác để trống. Cảnh báo không dùng bộ đếm nên giữ nguyên toàn bộ độ rộng.
- Các thông báo `Da het thoi gian dung do` và `Bat dau giam sat va canh bao` chỉ để hiển thị (`LCD_BANNER_MS = 3000`), không ảnh hưởng logic; bị xóa khi ENGINE ON, UNLOCK hoặc dừng giám sát.
- LCD cập nhật mỗi 1 giây nên trạng thái và bộ đếm có thể trễ tối đa khoảng 1 giây so với sự kiện thật. Nhật ký UART vẫn ghi đúng thời điểm.

- Cảnh báo vật có nhiệt mức 1: **không** có LED đỏ, còi hay chữ LCD; LED/LCD giữ như đang monitoring (LED vàng, `DANG GIAM SAT`). Chỉ gửi một dòng văn bản qua HC-06 khi vào mức 1.
- Cảnh báo vật có nhiệt mức 2: LED đỏ sáng liên tục, còi bíp nhanh hơn 120 ms mỗi 250 ms.
- Cảnh báo nhiệt độ cao: LED đỏ nhấp nháy 250 ms, còi kêu liên tục.
- Cửa sau mở quá lâu: LED vàng như monitoring, còi bíp ngắn 120 ms mỗi 10 giây.
- Khi cảnh báo nóng và cảnh báo vật có nhiệt cùng lúc, đầu ra ưu tiên cảnh báo nóng nhưng cờ của cảnh báo vật có nhiệt vẫn giữ nguyên. Khi cảnh báo nóng kết thúc, đầu ra tự chuyển về mức vật có nhiệt còn hiệu lực. Cảnh báo vật có nhiệt luôn đè nhắc nhở cửa mở lâu.
- UART ghi sự kiện riêng cho từng nhánh: `ALERT HEAT L1`, `ALERT HEAT L2`, `ALERT CABIN HOT` và `CABIN HOT clear`.

## Cấu hình thời gian

Chỉnh trong `Core/Inc/app_config.h`:

- `DOOR_CLOSE_WAIT_MS = 5000`
- `REMINDER_BEEP_COUNT = 3`, `REMINDER_BEEP_PERIOD_MS = 300`, `REMINDER_BEEP_ON_MS = 150`
- `CHECK_HOLDOFF_MS = 10000`
- `DOOR_OPEN_WARN_MS = 60000`
- `DOOR_OPEN_WARN_BEEP_PERIOD_MS = 10000`
- `DRIVER_EMPTY_STABLE_MS = 2000`
- `DRIVER_RETURN_STABLE_MS = 1500`
- `IR_REAR_STABLE_MS = 3000`
- `PIR_WARMUP_MS = 45000`
- `PIR_HOLD_MS = 8000`
- `TEMP_SAMPLE_PERIOD_MS = 5000`
- `TEMP_PAIR_MAX_AGE_MS = 7000`
- `DS18B20_CONVERT_MS = 100`
- `DS18B20_TIMEOUT_MS = 1000`
- `SEAT_DELTA_C = 3.0`
- `SEAT_DELTA_SUSTAIN_N = 3`
- `CABIN_HOT_TRIGGER_C = 45.0`
- `CABIN_HOT_CLEAR_C = 42.0`
- `CABIN_HOT_SAMPLES = 3`
- `HOT_LED_BLINK_MS = 250`
- `BUZZER_PERIOD_MS = 500`, `BUZZER_L2_PERIOD_MS = 250`, `BUZZER_ON_MS = 120`
- `SERVO_CLOSED_DEG`, `SERVO_OPEN_DEG`, `SERVO_MIN_US = 1000`, `SERVO_SPAN_US = 1000` (cần hiệu chuẩn trên cơ cấu thật)

## UART log

USART1 115200 8N1, một dòng trạng thái mỗi giây:

```text
t,ENG,LOCK,SEQ,DOOR,WAIT,MON,IR1,IR2,PIR,PTS,HEAT,APTS,HOT,HOTN,ST,T,SEAT
```

Trong đó `DOOR` = cửa mở, `WAIT` = đang chờ 5 giây, `PTS` = mask 3 bit IR2/PIR/nhiệt hiện tại, `HEAT` = mức cảnh báo vật có nhiệt (0/1/2), `APTS` = mask bằng chứng tại lần đổi mức gần nhất, `HOT` = cảnh báo nóng, `HOTN` = số mẫu nóng liên tiếp, `ST` = NORMAL/MONITORING/WAIT_DOOR/HEAT_L1/HEAT_L2/CABIN_HOT.

## Build bằng STM32CubeIDE

Project được cấu hình để build bằng **STM32CubeMX + STM32CubeIDE**, không dùng Makefile GNU Arm.

1. Mở project `hethonggiamsat_vxl` trong STM32CubeIDE.
2. Build cấu hình `Debug` hoặc `Release` bằng **Project → Build Project** (`Ctrl+B`).
3. Nạp firmware qua ST-Link bằng cấu hình launch có sẵn.

> **Không bấm Generate Code trong STM32CubeMX.** Các file `Core/Src/main.c`, `Core/Src/stm32f1xx_hal_msp.c` và `Core/Src/stm32f1xx_it.c` đã được viết tay và không có đầy đủ cặp `/* USER CODE BEGIN/END */`. Generate Code có thể ghi đè các file này. Đặc biệt, `HAL_MspInit()` trong `stm32f1xx_hal_msp.c` đang gọi `__HAL_AFIO_REMAP_SWJ_NOJTAG()` để giải phóng PB4 khỏi JTAG; mất file này thì IR2 sẽ không hoạt động. Chỉ mở `.ioc` để tham khảo cấu hình, không tái sinh mã.

File thực thi được tạo trong thư mục build của CubeIDE (`Debug/` hoặc `Release/` tùy cấu hình).

Thư mục `tests/` chỉ chứa test hành vi chạy trên máy tính, không nằm trong build STM32CubeIDE và không cần cho quá trình nạp firmware.

Chưa nạp và đo trên board thật; mức cảm biến cửa, góc servo, timing cảm biến, độ nhạy PIR, địa chỉ/độ tương phản LCD và ngưỡng nhiệt cần xác nhận bằng phần cứng.

## Kịch bản demo ngắn

1. Cấp nguồn: ENGINE OFF, UNLOCK, servo ở vị trí mở, LED xanh, LCD `SAN SANG`. Nếu cửa sau đang đóng, bộ đếm 5 giây bắt đầu ngay.
2. Nhấn PA4 (ENGINE ON), nhấn PA4 lần nữa (ENGINE OFF), rồi nhấn PA2 để LOCK (log `monitoring armed`). Nếu hành trình có mở cửa sau và IR2 thấy vật: còi bíp 3 lần, LCD nhắc kiểm tra ghế sau; nhấn PA5: LCD hiện `Da xac nhan kiem` / `tra ghe sau` kèm bộ đếm 10 → 00, hết giờ hiện `Da het thoi gian` / `dung do`. Rời ghế lái; sau 2 giây IR1 trống, monitoring bắt đầu và LED vàng sáng. LCD hiện `Bat dau giam sat` / `va canh bao` trong 3 giây, sau đó `DANG GIAM SAT`. Mỗi lần đóng cửa, LCD hiện `CUA DA DONG` kèm bộ đếm 5 → 00; mở cửa hiện `CUA SAU DA MO`.
3. Sau 5 giây, cho IR2 thấy vật liên tục 3 giây: một điểm, còi vẫn im. Thêm cạnh PIR LOW → HIGH (sau warm-up 45 giây) hoặc đủ 3 cặp nhiệt chênh ≥ 3 °C: cảnh báo mức 1, điện thoại nhận `CANH BAO L1: co vat nong o ghe sau (IR2+PIR)` (hoặc `IR2+TEMP`); LED, còi và LCD không đổi.
4. Khi đã mức 1, bổ sung bằng chứng còn thiếu để đủ IR2 + PIR + TEMP: nâng mức 2, LCD `VAT NHIET MUC 2`.
5. Để DHT11 ≥ 45 °C trong 3 mẫu: cảnh báo nóng ưu tiên LCD `NHIET DO CAO`, còi liên tục, LED đỏ nhấp nháy. Hạ xuống ≤ 42 °C: cảnh báo nóng tắt, đầu ra quay về trạng thái monitoring bình thường (mức 1 không có đầu ra tại chỗ), hoặc mức 2 nếu còn.
6. Nhấn PA2 để UNLOCK: monitoring dừng, cả hai nhánh cảnh báo được xóa, LCD trở về `SAN SANG`.
7. Mở cửa sau rồi đóng lại: bằng chứng IR2/PIR cũ bị xóa và bộ đếm 5 giây chạy lại từ đầu.
