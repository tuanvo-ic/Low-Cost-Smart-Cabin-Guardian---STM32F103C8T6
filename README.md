# Low-Cost Smart Cabin Guardian

### A Low-Cost Multi-Sensor System for Child and Pet Left-Behind Detection in Vehicles

<p align="center">
  <img src="./images/project_overview.png" alt="Low-Cost Smart Cabin Guardian - Vehicle Cutaway Concept" width="100%">
</p>

<p align="center">
  <strong>Detect · Monitor · Alert</strong><br>
  An embedded safety monitoring prototype based on STM32F103C8T6.
</p>

---

## 1. Project Overview

**Low-Cost Smart Cabin Guardian** is a low-cost embedded system designed to monitor the rear cabin of a vehicle and provide alerts when a potentially hazardous occupant or heated object remains inside after the vehicle has been parked and locked.

The system uses an STM32F103C8T6 microcontroller and multiple low-cost sensors to monitor:

- Rear-seat object presence.
- Motion inside the rear cabin.
- Temperature differences between the seat and cabin environment.
- Cabin temperature.
- Rear-door status.
- Driver-seat occupancy.

The system combines sensor evidence to determine different alert levels and provides feedback through an LCD, LEDs, a buzzer, and Bluetooth communication.

The current implementation is a hardware-oriented prototype intended for embedded systems development and demonstration.

## 2. Main Features

- **Multi-sensor monitoring:** Combines IR, PIR, DHT11, and DS18B20 sensors.
- **Trip-sequence verification:** Monitoring is enabled only after an ENGINE ON → ENGINE OFF → LOCK sequence.
- **Rear-door monitoring:** Detects rear-door opening and closing events.
- **Multi-level alerts:** Uses different sensor combinations to generate warning levels.
- **Cabin overheating detection:** Monitors high cabin temperature independently from the main heated-object detection logic.
- **Bluetooth notification:** Sends warning messages to a mobile phone through HC-06.
- **Local notification:** Uses a 16×2 LCD, three status LEDs, and a buzzer.
- **Non-blocking timing:** Uses HAL_GetTick()-based timing for monitoring delays and warning intervals.

## 3. Hardware Components

| Component | Function |
|---|---|
| STM32F103C8T6 (Blue Pill) | Main controller |
| IR1 | Driver-seat occupancy detection |
| IR2 | Rear-seat object detection |
| PIR | Rear-cabin motion detection |
| DS18B20 | Rear-seat temperature measurement |
| DHT11 | Cabin temperature and humidity measurement |
| Rear-door switch / Reed switch | Rear-door status detection |
| HC-06 | Bluetooth communication |
| LCD 16×2 I²C | System status and warning display |
| Servo motor | Door-lock mechanism demonstration |
| LEDs | System status indication |
| Buzzer | Audible warning |

## 4. System Architecture

The system is organized into four functional stages:

1. **Input acquisition:** Sensors monitor the driver seat, rear seat, cabin temperature, and rear-door status.
2. **Data processing:** STM32F103C8T6 processes sensor signals and evaluates operating conditions.
3. **Decision logic:** The firmware determines monitoring states and warning levels.
4. **Output notification:** The LCD, LEDs, buzzer, and Bluetooth module provide system feedback.

### Sensor roles

| Sensor | Detection role |
|---|---|
| IR1 | Determines whether the driver seat is occupied |
| IR2 | Detects an object on the rear seat |
| PIR | Detects new motion events in the rear cabin |
| DS18B20 | Measures rear-seat temperature |
| DHT11 | Measures cabin temperature and humidity |
| PB9 door switch | Detects rear-door opening and closing |

## 5. Pin Configuration

The following pin assignment corresponds to the current firmware implementation.

| STM32 Pin | Component | Configuration |
|---|---|---|
| PA0 | DS18B20 DATA | Open-drain, external 4.7 kΩ pull-up to 3.3 V |
| PA2 | LOCK/UNLOCK button | Input Pull-up |
| PA4 | ENGINE ON/OFF button | Input Pull-up |
| PA5 | Rear-seat inspection confirmation button | Input Pull-up |
| PA6 | Servo signal | TIM3_CH1, 50 Hz PWM |
| PA7 | DHT11 DATA | Open-drain, pull-up to 3.3 V |
| PA9 / PA10 | USART1 TX/RX | USB-UART, 115200 baud |
| PB0 | IR1 | Input Pull-up |
| PB1 | PIR | Input Pull-down |
| PB4 | IR2 | Input Pull-up |
| PB6 / PB7 | LCD SCL/SDA | I²C1, 100 kHz |
| PB9 | Rear-door switch | Input Pull-up |
| PB10 / PB11 | HC-06 TX/RX interface | USART3, 9600 baud |
| PB12 | Green LED | Output |
| PB13 | Yellow LED | Output |
| PB14 | Red LED | Output |
| PB15 | Buzzer | Output |
| PC13 | Heartbeat LED | Output |

**Important:** PA2 is exclusively used for LOCK/UNLOCK. PA5 is exclusively used to confirm that the rear seat has been checked. These functions are independent.

## 6. Operating Logic

### 6.1 Trip Sequence Verification

The system requires the following sequence before enabling rear-cabin monitoring:

```text
ENGINE ON
    |
    v
Vehicle trip cycle
    |
    v
ENGINE OFF
    |
    v
LOCK
    |
    v
Monitoring enabled
```

The system does not enable the main monitoring logic while the engine is running or before the vehicle is locked after an engine-off event.

Starting the engine again resets the previous trip sequence.

### 6.2 Rear-Seat Inspection Reminder

The system provides an additional reminder when the following conditions are met:

- The engine is OFF.
- The rear door has completed an opening-and-closing cycle.
- IR2 has detected an object during the defined evidence collection period.

When both conditions are satisfied, the buzzer sounds three times and the LCD displays:

```text
Luu y kiem tra
ghe sau
```

Pressing PA5 confirms that the rear seat has been checked.

The system then applies a 10-second monitoring holdoff before resuming normal monitoring.

### 6.3 Monitoring Conditions

Monitoring starts only when all the following conditions are satisfied:

- The trip sequence has been completed.
- The engine is OFF.
- The vehicle is LOCKED.
- IR1 continuously indicates an empty driver seat for 2 seconds.

If the driver returns and IR1 detects occupancy continuously for 1.5 seconds, monitoring stops and the accumulated rear-seat evidence is cleared.

### 6.4 Rear-Door Monitoring

The rear-door switch is connected to PB9.

When the rear door opens:

- Previous IR2/PIR evidence is cleared.
- The door-close waiting timer is cancelled.

After the door closes, the system waits 5 seconds before accepting new IR2 and PIR evidence.

Additional sensor conditions:

- IR2 must continuously detect an object for 3 seconds.
- PIR must generate a new LOW-to-HIGH transition.
- PIR has a 45-second startup warm-up period.

If the rear door remains open for more than 60 seconds during monitoring, the system displays a low-priority reminder and periodically activates the buzzer.

## 7. Multi-Level Alert System

The main heated-object detection logic uses the following sensor combination:

```text
IR2 && (PIR || TEMP)
```

Where:

- `IR2`: Rear-seat object detection.
- `PIR`: New rear-cabin motion evidence.
- `TEMP`: Valid temperature difference evidence.

### Alert Level 1 (L1)

Triggered by either:

```text
IR2 + PIR
```

or

```text
IR2 + TEMP
```

Behavior:

- Sends one Bluetooth notification when L1 is entered.
- Does not activate the red LED.
- Does not activate the buzzer.
- Does not replace the normal LCD monitoring display.

### Alert Level 2 (L2)

Triggered when all three conditions are present:

```text
IR2 + PIR + TEMP
```

Behavior:

- Red LED remains ON.
- Buzzer sounds periodically.
- LCD displays `VAT NHIET MUC 2`.
- Bluetooth notification repeats every 5 seconds.

### Alert Level 3 (L3) – Cabin Overheating

This warning branch operates independently of PIR and seat-temperature evidence, but still requires valid IR2 evidence.

Trigger conditions:

- DHT11 measures at least 45 °C for three consecutive valid samples.
- IR2 has established rear-seat object evidence.

Behavior:

- Red LED flashes.
- Buzzer sounds continuously.
- LCD displays `NHIET DO CAO`.
- Bluetooth notification repeats every 2 seconds.

The overheating warning clears when cabin temperature falls to 42 °C or below, or when monitoring ends.

### Alert Summary

| Level | Trigger | Notification |
|---|---|---|
| L1 | IR2 + PIR or IR2 + TEMP | Bluetooth |
| L2 | IR2 + PIR + TEMP | Red LED, buzzer, LCD, Bluetooth |
| L3 | IR2 evidence + cabin temperature ≥ 45 °C for 3 samples | Flashing red LED, continuous buzzer, LCD, Bluetooth |

The alert levels are retained during the same monitoring cycle and are cleared when monitoring ends.

## 8. Temperature Processing

Two temperature sensors are used for different purposes.

**DS18B20 – Rear-seat temperature**

- Measures the temperature at the rear-seat sensing point.
- Provides the seat-temperature input for heated-object detection.

**DHT11 – Cabin temperature**

- Measures cabin environmental temperature.
- Provides the reference temperature for seat-temperature comparison.
- Monitors cabin overheating.

The temperature evidence condition is:

```text
DS18B20 - DHT11 >= 3 °C
```

Three consecutive valid temperature sample pairs are required before TEMP evidence is accepted.

The temperature sampling interval is 5 seconds.

**Note:** The temperature difference is a heuristic sensor condition, not proof that a human or pet is present. Sensor accuracy, placement, sunlight, and environmental conditions can affect the result.

## 9. Bluetooth Communication

The HC-06 module communicates with the STM32 through USART3.

| Parameter | Value |
|---|---|
| Baud rate | 9600 |
| Data format | 8N1 |
| Interface | Bluetooth Classic SPP |
| TX | PB10 → HC-06 RXD |
| RX | PB11 ← HC-06 TXD |

The firmware sends text notifications when warning levels change.

Example messages:

```text
CANH BAO L1: co vat nong o ghe sau (IR2+PIR)

CANH BAO L2: vat nong o ghe sau (IR2+PIR+TEMP)

CANH BAO L3: nhiet do khoang cao 46.3C
```

L1 is sent once per alert event. L2 repeats every 5 seconds, while L3 repeats every 2 seconds.

A mobile phone can receive these messages using a Bluetooth Classic SPP terminal application.

## 10. LCD and LED Status

The LCD is a 16×2 character display.

Typical states include:

| State | LCD Message |
|---|---|
| Ready | `SAN SANG` |
| Monitoring | `DANG GIAM SAT` |
| Rear door opened | `CUA SAU DA MO` |
| Door waiting period | `CUA DA DONG` |
| L2 warning | `VAT NHIET MUC 2` |
| Cabin overheating | `NHIET DO CAO` |
| Rear-seat reminder | `Luu y kiem tra` |

LED behavior:

| LED | Meaning |
|---|---|
| Green | Ready / normal state |
| Yellow | Monitoring |
| Red | Warning |

The red LED flashes during the L3 cabin-overheating warning and remains ON during L2.

## 11. Firmware Configuration

Timing parameters are defined in:

```text
Core/Inc/app_config.h
```

Important parameters:

| Parameter | Default |
|---|---:|
| `DOOR_CLOSE_WAIT_MS` | 5000 ms |
| `CHECK_HOLDOFF_MS` | 10000 ms |
| `DOOR_OPEN_WARN_MS` | 60000 ms |
| `DRIVER_EMPTY_STABLE_MS` | 2000 ms |
| `DRIVER_RETURN_STABLE_MS` | 1500 ms |
| `IR_REAR_STABLE_MS` | 3000 ms |
| `PIR_WARMUP_MS` | 45000 ms |
| `TEMP_SAMPLE_PERIOD_MS` | 5000 ms |
| `SEAT_DELTA_C` | 3.0 °C |
| `CABIN_HOT_TRIGGER_C` | 45.0 °C |
| `CABIN_HOT_CLEAR_C` | 42.0 °C |

These parameters can be adjusted for hardware calibration and demonstration.

## 12. Build and Flash

### Development Environment

- STM32CubeIDE
- STM32CubeMX (configuration reference)
- STM32F103C8T6 Blue Pill
- ST-Link programmer
- USB-UART adapter for serial monitoring

### Build Instructions

1. Open the project `hethonggiamsat_vxl` in STM32CubeIDE.
2. Select `Debug` or `Release`.
3. Select **Project → Build Project** or press `Ctrl+B`.
4. Connect the ST-Link programmer.
5. Flash the firmware using the existing launch configuration.

**Important:** Do not use Generate Code in STM32CubeMX.

The following files have been manually implemented:

- `Core/Src/main.c`
- `Core/Src/stm32f1xx_hal_msp.c`
- `Core/Src/stm32f1xx_it.c`

Regenerating code may overwrite these implementations. In particular, the JTAG remapping configuration in `stm32f1xx_hal_msp.c` releases PB4 for IR2 operation.

The `tests/` directory contains host-side behavioral tests and is not required for the STM32CubeIDE firmware build.

## 13. Demonstration Scenarios

The prototype can be demonstrated using the following scenarios:

1. **System initialization:** Power on the board and verify the initial LCD and LED states.
2. **Trip sequence:** Press ENGINE ON, ENGINE OFF, then LOCK.
3. **Rear-seat reminder:** Open and close the rear door, satisfy the IR2 evidence condition, and verify the three-beep reminder.
4. **Confirmation:** Press PA5 and verify the 10-second holdoff.
5. **Normal monitoring:** Leave the driver seat empty and verify monitoring starts after the 2-second IR1 condition.
6. **L1 detection:** Establish IR2 evidence and then introduce PIR or temperature evidence.
7. **L2 detection:** Establish all three evidence conditions.
8. **L3 detection:** Raise the cabin temperature above the configured threshold for three consecutive samples.
9. **System reset:** Press UNLOCK and verify that monitoring and retained alerts are cleared.

## 14. Current Development Status

The firmware includes:

- Engine and lock sequence verification.
- Driver-seat monitoring.
- Rear-door event handling.
- IR2/PIR/temperature evidence processing.
- Three alert levels.
- Bluetooth notification.
- LCD, LED, and buzzer output management.
- Rear-seat inspection reminder.

**Hardware validation is still required.** The firmware behavior and configuration have been developed, but the original project notes indicate that final measurements on the physical board have not yet been completed.

The following items should be validated on the actual hardware:

- Sensor output polarity and detection range.
- DHT11 and DS18B20 measurement accuracy.
- PIR sensitivity and warm-up behavior.
- Servo movement and mechanical calibration.
- LCD I²C address and display contrast.
- Buzzer and LED output behavior.
- Bluetooth communication reliability.

## 15. Limitations

This project is an educational embedded-system prototype, not a certified automotive safety device.

The current sensor combination uses heuristic evidence to detect potentially hazardous conditions. It cannot guarantee human identification or reliably distinguish every child, pet, or inanimate object under all environmental conditions.

Further development should focus on sensor calibration, false-positive reduction, and validation using more realistic test conditions.

---

<p align="center">
  <strong>Low-Cost Smart Cabin Guardian</strong><br>
  Embedded Systems · STM32 · Multi-Sensor Monitoring · Vehicle Safety
</p>
