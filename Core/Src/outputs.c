/**
 ******************************************************************************
 * @file    outputs.c
 * @brief Three exclusive status LEDs, repeating buzzer, LCD 16x2 and
 *        PA6/TIM3_CH1 hardware servo PWM. The alarm has one latched level.
 ******************************************************************************
 */
#include "outputs.h"
#include "app_fsm.h"
#include "log_uart.h"
#include "main.h"
#include <stdio.h>
#include <string.h>

/*==================================================================
 *  0. DWT DELAY for LCD only; servo PWM is independent in TIM3
 *==================================================================*/
#if defined(HOST_TEST)
/* Host test: khong co DWT that, bo qua tre de khong crash. */
static void dwt_delay_us(uint32_t us) { (void)us; }
#else
static void dwt_delay_us(uint32_t us)
{
  uint32_t start = DWT->CYCCNT;   /* DWT enabled in temperature_init() */
  while ((DWT->CYCCNT - start) < (us * 72U)) { __NOP(); }
}
#endif

/* TIM3 (APB1 timer clock = 72 MHz); prescaler 71 gives 1 us per count. Hardware PWM
 * continues while DHT11 and 1-Wire timing code is running. */

void outputs_servo_deg(uint16_t deg)
{
  if (deg > SERVO_MAX_DEG) deg = SERVO_MAX_DEG;
  g.servo_deg = deg;
  TIM3->CCR1 = SERVO_MIN_US + ((uint32_t)deg * SERVO_SPAN_US) / SERVO_MAX_DEG;
}

void outputs_set_front_door(uint8_t open)
{
  outputs_servo_deg(open ? SERVO_OPEN_DEG : SERVO_CLOSED_DEG);
}

/*==================================================================
 *  2. LCD 1602 + PCF8574 (I2C1); mac dinh LCD_ENABLED = 1
 *==================================================================*/
#if LCD_ENABLED
static uint8_t  lcd_addr = 0;       /* dia chi 8-bit */
static uint8_t  lcd_ready = 0;
static uint32_t lcd_retry_ms = 0;
static char     lcd_cache[2][17];

/* PCF8574: P0=RS, P1=RW, P2=E, P3=BL, P4..P7=D4..D7 */
static uint8_t lcd_io_fail = 0;    /* I2C transmit gap loi, se reset va retry */
static uint32_t lcd_last_i2c_error = 0; /* xem o Debug Watches */

static uint8_t lcd_tx(uint8_t data)
{
  if (lcd_io_fail) return 0U;
  if (HAL_I2C_Master_Transmit(&hi2c1, lcd_addr, &data, 1,
                              LCD_I2C_TIMEOUT_MS) == HAL_OK) return 1U;
  lcd_last_i2c_error = HAL_I2C_GetError(&hi2c1);
  lcd_io_fail = 1U;
  lcd_ready = 0U;
  return 0U;
}



static void lcd_write4(uint8_t nibble, uint8_t rs)
{
  uint8_t v = (uint8_t)((nibble << 4) | (rs ? 0x01U : 0x00U) | 0x08U); /* BL = 1 */

  /* Xung E ngan (LCD_E_PULSE_US) de khong chan vong lap chinh ~70 ms/dong.
   * Neu LCD loi hien thi, tang LCD_E_PULSE_US. */
  if (!lcd_tx((uint8_t)(v | 0x04U))) { lcd_ready = 0; lcd_io_fail = 1; return; }
  dwt_delay_us(LCD_E_PULSE_US);
  if (!lcd_tx(v))                    { lcd_ready = 0; lcd_io_fail = 1; return; }
  dwt_delay_us(LCD_E_PULSE_US);
}

static void lcd_cmd(uint8_t c)
{
  lcd_write4((uint8_t)(c >> 4), 0);
  lcd_write4((uint8_t)(c & 0x0FU), 0);
}

static void lcd_data(uint8_t c)
{
  lcd_write4((uint8_t)(c >> 4), 1);
  lcd_write4((uint8_t)(c & 0x0FU), 1);
}

static void lcd_goto(uint8_t col, uint8_t row)
{
  lcd_cmd((uint8_t)(0x80U + col + (row ? 0x40U : 0x00U)));
}

static void lcd_print_pad(const char *s, uint8_t width)
{
  uint8_t n = 0;
  while (*s && n < width) { lcd_data((uint8_t)*s++); n++; }
  while (n < width)       { lcd_data(' ');        n++; }
}

/* Nha bus I2C bi LCD giu thap: xung SCL 9 lan roi tao dieu kien STOP */
static void lcd_hw_reset_bus(void)
{
  GPIO_InitTypeDef gpio = {0};
  volatile uint16_t d;

  /* Tam thoi dung PB6 (SCL), PB7 (SDA) nhu output open-drain de nha bus */
  __HAL_RCC_GPIOB_CLK_ENABLE();
  gpio.Pin   = GPIO_PIN_6 | GPIO_PIN_7;
  gpio.Mode  = GPIO_MODE_OUTPUT_OD;
  gpio.Pull  = GPIO_PULLUP;
  gpio.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOB, &gpio);

  HAL_GPIO_WritePin(GPIOB, GPIO_PIN_6 | GPIO_PIN_7, GPIO_PIN_SET);
  for (d = 0; d < 200U; d++) { __NOP(); }

  /* 9 xung SCL cho toi khi SDA duoc tha len 1 */
  for (uint8_t i = 0; i < 9U; i++) {
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_6, GPIO_PIN_RESET);
    for (d = 0; d < 200U; d++) { __NOP(); }
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_6, GPIO_PIN_SET);
    for (d = 0; d < 200U; d++) { __NOP(); }
    if (HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_7) == GPIO_PIN_SET) break;
  }

  /* STOP: SDA tha xuong 0 roi len 1 trong khi SCL dang cao */
  HAL_GPIO_WritePin(GPIOB, GPIO_PIN_7, GPIO_PIN_RESET);
  for (d = 0; d < 200U; d++) { __NOP(); }
  HAL_GPIO_WritePin(GPIOB, GPIO_PIN_6, GPIO_PIN_SET);
  for (d = 0; d < 200U; d++) { __NOP(); }
  HAL_GPIO_WritePin(GPIOB, GPIO_PIN_7, GPIO_PIN_SET);
  for (d = 0; d < 200U; d++) { __NOP(); }

  HAL_I2C_DeInit(&hi2c1);
  HAL_I2C_Init(&hi2c1);
}

/* Nhan dien module bang giao dich GHI co ACK (HAL_OK) - cung co che voi ban lab.
 * Byte tham do 0x08: RS=0, E=0, BL=1 -> LCD nhan lenh 0x00 (clear display), vo hai. */
static uint8_t lcd_try_addr(uint8_t addr7)
{
  uint8_t probe = 0x08U;

  if (HAL_I2C_Master_Transmit(&hi2c1, (uint16_t)(addr7 << 1), &probe, 1,
                              LCD_PROBE_TIMEOUT_MS) == HAL_OK) {
    lcd_addr = (uint8_t)(addr7 << 1);
    log_evt("[I2C] LCD ACK tai dia chi 0x%02X", addr7);
    return 1U;
  }
  if (hi2c1.State != HAL_I2C_STATE_READY) {
    lcd_hw_reset_bus();
  }
  return 0U;
}

/* Thu 0x27/0x3F truoc, roi quet toan bo dai PCF8574 (0x20-0x27) va PCF8574A (0x38-0x3F) */
static uint8_t lcd_probe_scan(void)
{
  if (lcd_try_addr(0x27U)) return 1U;
  if (lcd_try_addr(0x3FU)) return 1U;
  for (uint8_t a = 0x20U; a <= 0x27U; a++) { if (lcd_try_addr(a)) return 1U; }
  for (uint8_t a = 0x38U; a <= 0x3FU; a++) { if (lcd_try_addr(a)) return 1U; }
  return 0U;
}

static void lcd_init_sequence(void)
{
  lcd_ready = 0U;
  lcd_io_fail = 0U;
  lcd_last_i2c_error = 0U;
  /* HD44780 POR/4-bit: 0x3 ba lan, 0x2 mot lan, KHONG
   * gui 0x33/0x32 bang hai nibble khi LCD con o mode 8 bit. */
  HAL_Delay(50);
  lcd_write4(0x03U, 0U); HAL_Delay(5);
  lcd_write4(0x03U, 0U); HAL_Delay(5);
  lcd_write4(0x03U, 0U); HAL_Delay(2);
  lcd_write4(0x02U, 0U); HAL_Delay(2);
  lcd_cmd(0x28U); HAL_Delay(2);   /* 2 dong, font 5x8 */
  lcd_cmd(0x08U); HAL_Delay(2);   /* tam tat display khi reset */
  lcd_cmd(0x01U); HAL_Delay(3);   /* clear display */
  lcd_cmd(0x06U); HAL_Delay(2);   /* cursor tu tang */
  lcd_cmd(0x0CU); HAL_Delay(2);   /* bat hien thi, an con tro */

  if (lcd_io_fail) {
    lcd_ready = 0U;
    return;
  }
  memset(lcd_cache, 0, sizeof(lcd_cache));
  lcd_ready = 1U;
  /* Thu in ngay, de phan biet LCD khong init va loi ung dung.
   * Task_1s se thay bang trang thai thong thuong. */
  lcd_goto(0U, 0U);
  lcd_print_pad("LCD 1602 READY", 16U);
  lcd_goto(0U, 1U);
  lcd_print_pad("STM32 START...", 16U);
}

static void lcd_try_init(uint32_t now_ms)
{
  static uint32_t last_fail_log_ms = 0;

  if (lcd_ready) return;
  if (lcd_retry_ms && (now_ms - lcd_retry_ms) < LCD_RETRY_MS) return;

  lcd_retry_ms = now_ms;
  if (lcd_probe_scan()) {
    lcd_init_sequence();
    if (lcd_ready) {
      log_evt("[LCD] OK addr=0x%02X", (unsigned)(lcd_addr >> 1));
      return;
    }
    log_evt("[LCD] ACK nhung khoi tao that bai, I2C error=0x%08lX",
            (unsigned long)lcd_last_i2c_error);
    return;
  }

  /* Limit missing-LCD log to one line per 10 s. */
  if ((now_ms - last_fail_log_ms) >= 10000U) {
    last_fail_log_ms = now_ms;
    log_evt("[LCD] KHONG TIM THAY PCF8574 (0x20-0x27 / 0x38-0x3F). "
            "Kiem tra: SDA=PB7 SCL=PB6 dung chua, LCD VCC=5V, GND chung, "
            "bien tro contrast, jumper A0-A2.");
  }
}

#else  /* LCD_ENABLED = 0: bo qua LCD, chi giu stub (khong goi nua) */
static uint8_t  lcd_ready __attribute__((unused)) = 0;
static void     lcd_hw_reset_bus(void) __attribute__((unused));
static void     lcd_hw_reset_bus(void) { (void)0; }
static void     lcd_try_init(uint32_t now_ms) __attribute__((unused));
static void     lcd_try_init(uint32_t now_ms) { (void)now_ms; }
#endif /* LCD_ENABLED */

/*==================================================================
 *  3. CENTRAL ALARM VIEW, LED AND BUZZER
 *==================================================================*/
typedef enum {
  OUT_VIEW_NORMAL = 0,
  OUT_VIEW_REMINDER,
  OUT_VIEW_MONITORING,
  OUT_VIEW_DOOR_LONG,
  OUT_VIEW_HEAT_L2,
  OUT_VIEW_CABIN_HOT
} output_view_t;

/* Rear door has stayed open too long during MONITORING. This is only a
 * low-priority convenience warning, never an alarm/evidence point. */
static uint8_t door_warn_tracking, door_long_warn, door_long_logged;
static uint32_t door_warn_since_ms;

static void outputs_track_door_warning(uint32_t now_ms)
{
  if (!g.monitoring || !g.door_open) {
    door_warn_tracking = 0U;
    door_long_warn = 0U;
    door_long_logged = 0U;
    return;
  }
  if (!door_warn_tracking) {
    door_warn_tracking = 1U;
    door_warn_since_ms = now_ms;
    door_long_warn = 0U;
    door_long_logged = 0U;
    return;
  }
  if (!door_long_warn &&
      (uint32_t)(now_ms - door_warn_since_ms) >= DOOR_OPEN_WARN_MS) {
    door_long_warn = 1U;
    if (!door_long_logged) {
      door_long_logged = 1U;
      log_evt("DOOR open too long: >%lu ms during monitoring",
              (unsigned long)DOOR_OPEN_WARN_MS);
    }
  }
}

/* Single priority resolver: cabin heat > object L2 > door-open warning >
 * monitoring. Object L1 has no local output (phone notification only). */
static output_view_t outputs_alarm_view(void)
{
  if (g.cabin_hot_alarm) return OUT_VIEW_CABIN_HOT;
  if (g.heat_alarm_level >= 2U) return OUT_VIEW_HEAT_L2;
  if (door_long_warn) return OUT_VIEW_DOOR_LONG;
  if (g.monitoring) return OUT_VIEW_MONITORING;
  if (g.reminder_active) return OUT_VIEW_REMINDER;
  return OUT_VIEW_NORMAL;
}

/* The only place that drives buzzer and status LEDs. Both alarm branches are
 * read here so one branch can never overwrite the output of the other. */
void outputs_update_alarm(uint32_t now_ms)
{
  output_view_t view;
  uint8_t green = 0U, yellow = 0U, red = 0U, buzz = 0U;

  outputs_track_door_warning(now_ms);
  view = outputs_alarm_view();
  switch (view) {
    case OUT_VIEW_CABIN_HOT:
      /* Continuous buzzer, blinking red LED. */
      red = ((uint32_t)((now_ms - g.cabin_hot_ms) / HOT_LED_BLINK_MS) & 1U) ? 0U : 1U;
      buzz = 1U;
      break;
    case OUT_VIEW_HEAT_L2:
      red = 1U;
      buzz = ((uint32_t)(now_ms - g.heat_alarm_ms) %
              BUZZER_L2_PERIOD_MS) < BUZZER_ON_MS;
      break;
    case OUT_VIEW_DOOR_LONG:
      yellow = 1U;
      buzz = ((uint32_t)(now_ms - door_warn_since_ms) %
              DOOR_OPEN_WARN_BEEP_PERIOD_MS) < BUZZER_ON_MS;
      break;
    case OUT_VIEW_MONITORING:
      yellow = 1U;
      break;
    case OUT_VIEW_REMINDER: {
      /* Rear-seat reminder: REMINDER_BEEP_COUNT short beeps, then quiet. */
      uint32_t el = (uint32_t)(now_ms - g.reminder_start_ms);
      green = 1U;
      buzz = (el < (uint32_t)REMINDER_BEEP_COUNT * REMINDER_BEEP_PERIOD_MS) &&
             ((el % REMINDER_BEEP_PERIOD_MS) < REMINDER_BEEP_ON_MS);
      break;
    }
    case OUT_VIEW_NORMAL:
    default:
      green = 1U;
      break;
  }

  HAL_GPIO_WritePin(PIN_LED_GREEN_Port,
                    PIN_LED_GREEN_Pin | PIN_LED_YELLOW_Pin | PIN_LED_RED_Pin,
                    GPIO_PIN_RESET);
  if (green) HAL_GPIO_WritePin(PIN_LED_GREEN_Port, PIN_LED_GREEN_Pin, GPIO_PIN_SET);
  else if (yellow) HAL_GPIO_WritePin(PIN_LED_YELLOW_Port, PIN_LED_YELLOW_Pin, GPIO_PIN_SET);
  else if (red) HAL_GPIO_WritePin(PIN_LED_RED_Port, PIN_LED_RED_Pin, GPIO_PIN_SET);
  HAL_GPIO_WritePin(PIN_BUZZER_Port, PIN_BUZZER_Pin,
                    buzz ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

static uint8_t heartbeat = 0U;

/*==================================================================
 *  4. API
 *==================================================================*/
void outputs_init(void)
{
  heartbeat=0U;
  door_warn_tracking = 0U;
  door_long_warn = 0U;
  door_long_logged = 0U;
  door_warn_since_ms = 0U;
  __HAL_RCC_TIM3_CLK_ENABLE();
  TIM3->CR1 = 0U;
  TIM3->PSC = SERVO_TIMER_PSC;
  TIM3->ARR = SERVO_TIMER_ARR;
  TIM3->CCR1 = SERVO_MIN_US + ((uint32_t)SERVO_OPEN_DEG * SERVO_SPAN_US) / SERVO_MAX_DEG;
  TIM3->CCMR1 = (6U << TIM_CCMR1_OC1M_Pos) | TIM_CCMR1_OC1PE;
  TIM3->CCER = TIM_CCER_CC1E;   /* general-purpose timer: no BDTR/MOE */
  TIM3->CR1 = TIM_CR1_ARPE;
  TIM3->EGR = TIM_EGR_UG;
  TIM3->CR1 |= TIM_CR1_CEN;
  g.servo_deg = SERVO_OPEN_DEG;

  HAL_GPIO_WritePin(PIN_LED_GREEN_Port,
                    PIN_LED_GREEN_Pin | PIN_LED_YELLOW_Pin | PIN_LED_RED_Pin | PIN_BUZZER_Pin,
                    GPIO_PIN_RESET);

  lcd_ready = 0;
#if LCD_ENABLED
  lcd_addr = 0;
  lcd_retry_ms = 0;

  /* Giai phong bus I2C truoc khi do (LCD co the bi ket giua byte do reset SWD) */
  lcd_hw_reset_bus();

  lcd_try_init(HAL_GetTick());
#endif
}

void outputs_task_10ms(uint32_t now_ms)
{
  outputs_update_alarm(now_ms);

  /* LED heartbeat PC13: dao moi 500 ms -> 1 Hz ca chu ky */
  if ((now_ms % 500U) < 250U) {
    if (!heartbeat) { heartbeat = 1; HAL_GPIO_TogglePin(PIN_HEARTBEAT_Port, PIN_HEARTBEAT_Pin); }
  } else {
    heartbeat = 0;
  }
}

/* ---------------- LCD: dinh dang + cap nhat ----------------*/
#if LCD_ENABLED
/* fmt_1dec dung chung trong app.c. */

/* Non-alarm status text. Line 2 keeps columns 14-15 for a fixed 2-digit
 * seconds counter (LCD_COUNTER_COL); alarms never use the counter, so their
 * texts keep the full width. Display only: nothing here changes any state. */
static uint32_t lcd_ms_left(uint32_t start_ms, uint32_t total_ms)
{
  uint32_t el = (uint32_t)(g.uptime_ms - start_ms);
  return el >= total_ms ? 0U : total_ms - el;
}

static void lcd_l2_counter(char *l2, const char *text, uint32_t left_ms)
{
  uint32_t s = (left_ms + 999U) / 1000U;
  char num[4];
  if (s > 99U) s = 99U;
  num[0] = (char)('0' + (s / 10U));
  num[1] = (char)('0' + (s % 10U));
  num[2] = '\0';
  snprintf(l2, 24, "%-14.14s%s", text, num);
}

/* kind: 0 = normal, 1 = rear-seat reminder pending, 2 = monitoring */
static void lcd_status_lines(uint8_t kind, char *l1, char *l2)
{
  if (g.holdoff_active) {                 /* PA5 confirmed, 10 s countdown */
    snprintf(l1, 24, "Da xac nhan kiem");
    lcd_l2_counter(l2, "tra ghe sau",
                   lcd_ms_left(g.holdoff_start_ms, CHECK_HOLDOFF_MS));
    return;
  }
  if (kind == 1U) {                       /* reminder, waiting for PA5 */
    snprintf(l1, 24, "Luu y kiem tra");   /* full text does not fit one 16-char row */
    snprintf(l2, 24, "ghe sau");
    return;
  }
  if (g.lcd_banner != LCD_BANNER_NONE &&
      (uint32_t)(g.uptime_ms - g.lcd_banner_ms) < LCD_BANNER_MS) {
    if (g.lcd_banner == LCD_BANNER_HOLDOFF_END) {
      snprintf(l1, 24, "Da het thoi gian");
      snprintf(l2, 24, "dung do");
    } else {
      snprintf(l1, 24, "Bat dau giam sat");
      snprintf(l2, 24, "va canh bao");
    }
    return;
  }
  if (g.door_open) {
    snprintf(l2, 24, "CUA SAU DA MO");
  } else if (g.door_wait) {                /* door closed, 5 s settle countdown */
    lcd_l2_counter(l2, "CUA DA DONG",
                   lcd_ms_left(g.door_closed_ms, DOOR_CLOSE_WAIT_MS));
  } else if (kind == 2U) {
    snprintf(l2, 24, "DANG GIAM SAT");
  } else {
    snprintf(l2, 24, "SAN SANG");
  }
}

static void lcd_build_lines(char *l1, char *l2)
{
  char tbuf[8];
  char suffix[5];
  const char *engine = g.engine_on ? "ON" : "OFF";
  unsigned sn = 0U;

  if (!g.seat_valid) { suffix[sn++] = '!'; suffix[sn++] = 'S'; }
  if (!g.temp_valid) { suffix[sn++] = '!'; suffix[sn++] = 'D'; }
  suffix[sn] = '\0';

  fmt_temp_display(tbuf,sizeof(tbuf),g.temp_c,g.temp_valid,g.temp_saturated);
  snprintf(l1,24,"T=%sC XE:%s%s",tbuf,engine,suffix);
  if (strlen(l1) > 16U) {
    /* Keep both status suffixes inside a 16-character HD44780 line. */
    snprintf(l1,24,"T=%sC %s%s",tbuf,engine,suffix);
  }
  switch (outputs_alarm_view()) {
    case OUT_VIEW_CABIN_HOT:
      snprintf(l2,24,"NHIET DO CAO");
      break;
    case OUT_VIEW_HEAT_L2:
      snprintf(l2,24,"VAT NHIET MUC 2");
      break;
    case OUT_VIEW_DOOR_LONG:
      snprintf(l2,24,"CUA SAU MO LAU");
      break;
    case OUT_VIEW_REMINDER:
      lcd_status_lines(1U, l1, l2);
      break;
    case OUT_VIEW_MONITORING:
      lcd_status_lines(2U, l1, l2);
      break;
    case OUT_VIEW_NORMAL:
    default:
      lcd_status_lines(0U, l1, l2);
      break;
  }
}

#ifdef HOST_TEST
void outputs_debug_lcd_lines(char *line1, char *line2)
{
  lcd_build_lines(line1, line2);
}
#endif
#endif /* LCD_ENABLED */

#if LCD_ENABLED
static void lcd_update_line(uint8_t row, const char *s)
{
  char padded[17];
  uint8_t n = 0U;
  memset(padded, ' ', 16U);
  while (s[n] && n < 16U) { padded[n] = s[n]; n++; }
  padded[16] = '\0';

  if (memcmp(lcd_cache[row], padded, 16U) == 0) return;
  lcd_goto(0U, row);
  if (!lcd_ready) return;
  lcd_print_pad(padded, 16U);
  if (lcd_ready) memcpy(lcd_cache[row], padded, sizeof(padded));
}
#endif

void outputs_task_1s(uint32_t now_ms)
{
#if LCD_ENABLED
  char l1[24];
  char l2[24];
  lcd_try_init(now_ms);
  if (!lcd_ready) return;

  lcd_build_lines(l1, l2);
  lcd_update_line(0U, l1);
  if (lcd_ready) lcd_update_line(1U, l2);
#else
  (void)now_ms;
#endif /* LCD_ENABLED */
}
