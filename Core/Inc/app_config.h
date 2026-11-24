/* STM32F103C8T6 Blue Pill pin map and demo timing. */
#ifndef __APP_CONFIG_H
#define __APP_CONFIG_H
#include "stm32f1xx_hal.h"

#define PIN_DS18B20_Port GPIOA
#define PIN_DS18B20_Pin GPIO_PIN_0
#define PIN_ENGINE_Port GPIOA
#define PIN_ENGINE_Pin GPIO_PIN_4
#define PIN_LOCK_Port GPIOA
#define PIN_LOCK_Pin GPIO_PIN_2   /* LOCK/UNLOCK button */
#define PIN_CONFIRM_Port GPIOA
#define PIN_CONFIRM_Pin GPIO_PIN_5   /* button: driver confirms rear seat was checked */
#define PIN_TEMP_Port GPIOA
#define PIN_TEMP_Pin GPIO_PIN_7
#define PIN_SERVO_Port GPIOA
#define PIN_SERVO_Pin GPIO_PIN_6  /* TIM3_CH1, default mapping (no AFIO remap) */
#define PIN_LOG_TX_Port GPIOA
#define PIN_LOG_TX_Pin GPIO_PIN_9
#define PIN_LOG_RX_Port GPIOA
#define PIN_LOG_RX_Pin GPIO_PIN_10
#define PIN_BT_TX_Port GPIOB
#define PIN_BT_TX_Pin GPIO_PIN_10   /* USART3_TX -> HC-06 RXD */
#define PIN_BT_RX_Port GPIOB
#define PIN_BT_RX_Pin GPIO_PIN_11   /* USART3_RX <- HC-06 TXD (not used by the logic yet) */
#define PIN_IR1_Port GPIOB
#define PIN_IR1_Pin GPIO_PIN_0
#define PIN_PIR_Port GPIOB
#define PIN_PIR_Pin GPIO_PIN_1
#define PIN_IR2_Port GPIOB
#define PIN_IR2_Pin GPIO_PIN_4
#define PIN_LCD_SCL_Port GPIOB
#define PIN_LCD_SCL_Pin GPIO_PIN_6
#define PIN_LCD_SDA_Port GPIOB
#define PIN_LCD_SDA_Pin GPIO_PIN_7
#define PIN_DOOR_Port GPIOB
#define PIN_DOOR_Pin GPIO_PIN_9
#define PIN_LED_GREEN_Port GPIOB
#define PIN_LED_GREEN_Pin GPIO_PIN_12
#define PIN_LED_YELLOW_Port GPIOB
#define PIN_LED_YELLOW_Pin GPIO_PIN_13
#define PIN_LED_RED_Port GPIOB
#define PIN_LED_RED_Pin GPIO_PIN_14
#define PIN_BUZZER_Port GPIOB
#define PIN_BUZZER_Pin GPIO_PIN_15
#define PIN_HEARTBEAT_Port GPIOC
#define PIN_HEARTBEAT_Pin GPIO_PIN_13

/* Công tắc cửa trên PB9 dùng pull-up. Mặc định theo kiểu công tắc hành trình
 * thường mở (NO) hoặc reed: cửa đóng thì tiếp điểm nối GND -> LOW, cửa mở
 * thì tiếp điểm hở -> HIGH. Vì vậy HIGH = cửa mở.
 * Nếu module thực tế có cực tính ngược, chỉ đổi DOOR_OPEN_LEVEL. */
#define DOOR_OPEN_LEVEL GPIO_PIN_SET
#define DOOR_GPIO_PULL GPIO_PULLUP
#define INPUT_DEBOUNCE_MS 30U
#define IR_DEBOUNCE_MS 50U
#define DOOR_DEBOUNCE_MS 50U
#define DOOR_CLOSE_WAIT_MS 5000U
#define DOOR_OPEN_WARN_MS 60000U
#define DOOR_OPEN_WARN_BEEP_PERIOD_MS 10000U
#define DRIVER_EMPTY_STABLE_MS 2000U
#define REMINDER_BEEP_COUNT 3U
#define REMINDER_BEEP_PERIOD_MS 300U
#define REMINDER_BEEP_ON_MS 150U
#define CHECK_HOLDOFF_MS 10000U
#define LCD_BANNER_MS 3000U   /* how long a one-shot LCD status banner stays */
#define DRIVER_RETURN_STABLE_MS 1500U
#define IR_REAR_STABLE_MS 3000U
#define PIR_WARMUP_MS 45000U
#define PIR_HOLD_MS 8000U
#define TEMP_SAMPLE_PERIOD_MS 5000U
#define TEMP_PAIR_MAX_AGE_MS 7000U
#define DS18B20_CONVERT_MS 100U
#define DS18B20_TIMEOUT_MS 1000U
#define SEAT_DELTA_C 3.0f
#define SEAT_DELTA_SUSTAIN_N 3U
#define CABIN_HOT_TRIGGER_C 45.0f
#define CABIN_HOT_CLEAR_C 42.0f
#define CABIN_HOT_SAMPLES 3U
#define HOT_LED_BLINK_MS 250U
#define BUZZER_PERIOD_MS 500U
#define BUZZER_L2_PERIOD_MS 250U
#define BUZZER_ON_MS 120U

/* Adjust these for the physical latch and servo. TIM3 is 1 MHz / 50 Hz.
 * Standard hobby servo: 1000 us = 0 deg, 2000 us = 180 deg. The mechanical
 * latch must still be calibrated on the real linkage; these are only safe
 * starting values. */
/* 0 = servo is only set open at boot (no button moves it); 1 = LOCK/UNLOCK (PA2) also moves it.
 * PA5 is the rear-seat CONFIRM button and never moves the servo. */
#define LOCK_DRIVES_SERVO 0U
#define SERVO_CLOSED_DEG 0U
#define SERVO_OPEN_DEG 90U
#define SERVO_MIN_US 1000U
#define SERVO_SPAN_US 1000U
#define SERVO_MAX_DEG 180U
#define SERVO_TIMER_PSC 71U
#define SERVO_TIMER_ARR 19999U

#define LCD_ENABLED 1
#define LCD_I2C_TIMEOUT_MS 5U
#define LCD_PROBE_TIMEOUT_MS 2U
#define LCD_RETRY_MS 2000U
#define LCD_E_PULSE_US 50U
#define LOG_BAUD 115200U
#define BT_BAUD 9600U   /* HC-06 factory default */
/* Phone notifications: L1 once per episode; L2 and L3 repeat while active, the
 * higher the level the faster (L3 fastest). The first message is sent at once. */
#define BT_L2_REPEAT_MS 5000U
#define BT_L3_REPEAT_MS 2000U
#define IWDG_RELOAD 1000U
#endif
