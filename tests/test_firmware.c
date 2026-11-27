#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "main.h"
#include "app.h"
#include "app_fsm.h"
#include "inputs.h"
#include "outputs.h"
#include "seat_thermal.h"
#include "dht11.h"
#include "ds18b20.h"

UART_HandleTypeDef huart1;
UART_HandleTypeDef huart3;
static char bt_text[8192];
I2C_HandleTypeDef hi2c1;
uint8_t dht11_error, dht11_saturated, ds18b20_error;

static uint32_t now_ms;
static uint8_t pin[3][16], out[3][16];
static float cabin_c, seat_c;
static uint8_t cabin_ok, seat_ok, ds_done;
static unsigned ds_starts, ds_reads, dht_reads;
static unsigned pass_n, fail_n;
static char log_text[16384];

static int port_id(GPIO_TypeDef *port)
{
  return port == GPIOA ? 0 : port == GPIOB ? 1 : 2;
}
static void set_pin(GPIO_TypeDef *port, uint16_t bit, int high)
{
  for (unsigned k = 0; k < 16U; k++)
    if (bit & (1U << k)) pin[port_id(port)][k] = (uint8_t)high;
}
static int output(GPIO_TypeDef *port, uint16_t bit)
{
  return out[port_id(port)][__builtin_ctz((unsigned)bit)];
}
static void check(const char *name, int ok)
{
  if (ok) pass_n++; else fail_n++;
  printf("%s | %s\n", ok ? "PASS" : "FAIL", name);
}
static void check_one_led(const char *name)
{
  check(name, output(GPIOB, GPIO_PIN_12) + output(GPIOB, GPIO_PIN_13) +
              output(GPIOB, GPIO_PIN_14) == 1);
}
static unsigned count_text(const char *needle)
{
  unsigned n = 0U;
  const char *p = log_text;
  size_t len = strlen(needle);
  while ((p = strstr(p, needle)) != NULL) {
    n++;
    p += len;
  }
  return n;
}

uint32_t HAL_GetTick(void) { return now_ms; }
void HAL_Delay(uint32_t ms) { now_ms += ms; }
GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef *port, uint16_t bit)
{
  return pin[port_id(port)][__builtin_ctz((unsigned)bit)] ? GPIO_PIN_SET : GPIO_PIN_RESET;
}
void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint16_t bits, GPIO_PinState state)
{
  for (unsigned k = 0; k < 16U; k++)
    if (bits & (1U << k)) out[port_id(port)][k] = (uint8_t)(state == GPIO_PIN_SET);
}
void HAL_GPIO_TogglePin(GPIO_TypeDef *port, uint16_t bit)
{
  out[port_id(port)][__builtin_ctz((unsigned)bit)] ^= 1U;
}
void HAL_GPIO_Init(GPIO_TypeDef *port, GPIO_InitTypeDef *cfg) { (void)port; (void)cfg; }
HAL_StatusTypeDef HAL_I2C_Master_Transmit(I2C_HandleTypeDef *h, uint16_t addr,
    uint8_t *data, uint16_t n, uint32_t timeout)
{
  (void)h; (void)addr; (void)data; (void)n; (void)timeout;
  return HAL_ERROR;
}
uint32_t HAL_I2C_GetError(I2C_HandleTypeDef *h) { (void)h; return 0U; }
HAL_StatusTypeDef HAL_I2C_DeInit(I2C_HandleTypeDef *h) { (void)h; return HAL_OK; }
HAL_StatusTypeDef HAL_I2C_Init(I2C_HandleTypeDef *h) { (void)h; return HAL_OK; }
HAL_StatusTypeDef HAL_UART_Transmit(UART_HandleTypeDef *h, const uint8_t *data,
    uint16_t n, uint32_t timeout)
{
  char *dst = (h == &huart3) ? bt_text : log_text;
  size_t cap = (h == &huart3) ? sizeof(bt_text) : sizeof(log_text);
  size_t used = strlen(dst);
  (void)timeout;
  if (used + n < cap) {
    memcpy(dst + used, data, n);
    dst[used + n] = 0;
  }
  return HAL_OK;
}

void ds18b20_init(void) { }
uint8_t ds18b20_start_conversion(void)
{
  ds_starts++;
  ds18b20_error = seat_ok ? 0U : 1U;
  return seat_ok;
}
uint8_t ds18b20_conversion_done(void)
{
  return ds_done;
}
uint8_t ds18b20_read_result(float *temp_c)
{
  ds_reads++;
  if (!seat_ok) { ds18b20_error = 1U; return 0U; }
  *temp_c = seat_c;
  ds18b20_error = 0U;
  return 1U;
}
uint8_t dht11_read(float *temp_c, float *humidity)
{
  dht_reads++;
  if (!cabin_ok) { dht11_error = 4U; return 0U; }
  *temp_c = cabin_c;
  *humidity = 50.0f;
  dht11_error = dht11_saturated = 0U;
  return 1U;
}

static void advance(uint32_t ms)
{
  for (uint32_t t = 0; t < ms; t += 10U) {
    now_ms += 10U;
    app_run();
  }
}
static void button(GPIO_TypeDef *port, uint16_t bit)
{
  set_pin(port, bit, 0);
  advance(50U);
  set_pin(port, bit, 1);
  advance(50U);
}
static void door_open(void) { set_pin(GPIOB, GPIO_PIN_9, 1); advance(150U); }
static void door_close(void) { set_pin(GPIOB, GPIO_PIN_9, 0); advance(150U); }
static void ir_rear(int occupied) { set_pin(GPIOB, GPIO_PIN_4, !occupied); }
static void ir_front(int occupied) { set_pin(GPIOB, GPIO_PIN_0, !occupied); }
static void pir(int high) { set_pin(GPIOB, GPIO_PIN_1, high); }
static void pir_edge(void) { pir(0); advance(150U); pir(1); advance(150U); }
static unsigned count_beeps(uint32_t ms)   /* buzzer on-episodes, incl. one already on */
{
  int prev = output(GPIOB, GPIO_PIN_15);
  unsigned n = prev ? 1U : 0U;
  for (uint32_t t = 0; t < ms; t += 10U) {
    int cur;
    advance(10U);
    cur = output(GPIOB, GPIO_PIN_15);
    if (cur && !prev) n++;
    prev = cur;
  }
  return n;
}

static void fixture_csr(uint32_t csr)
{
  memset(&g, 0, sizeof(g));
  memset(pin, 0, sizeof(pin));
  memset(out, 0, sizeof(out));
  memset(&audit_tim3, 0, sizeof(audit_tim3));
  memset(&audit_rcc, 0, sizeof(audit_rcc));
  audit_rcc.CSR = csr;
  now_ms = 0U;
  log_text[0] = 0;
  bt_text[0] = 0;
  ds_starts = ds_reads = dht_reads = 0U;
  cabin_c = 25.0f; seat_c = 25.0f;
  cabin_ok = seat_ok = ds_done = 1U;
  hi2c1.State = HAL_I2C_STATE_READY;
  set_pin(GPIOA, GPIO_PIN_2 | GPIO_PIN_4 | GPIO_PIN_5, 1);
  set_pin(GPIOB, GPIO_PIN_0 | GPIO_PIN_4, 1);
  app_init();
  advance(10U);
}
static void fixture(void) { fixture_csr(3U); }
static void lock_only(void) { button(GPIOA, GPIO_PIN_2); }   /* LOCK without any trip cycle */
static void arm_car(void)
{
  button(GPIOA, GPIO_PIN_4);   /* ENGINE ON  */
  button(GPIOA, GPIO_PIN_4);   /* ENGINE OFF */
  button(GPIOA, GPIO_PIN_2);   /* LOCK       */
}
static void reminder_pending(void)   /* door cycle in OFF, 5 s wait, ENGINE ON, IR2, ENGINE OFF */
{
  door_open(); door_close();
  advance(DOOR_CLOSE_WAIT_MS + 100U);
  button(GPIOA, GPIO_PIN_4);
  ir_rear(1); advance(200U); ir_rear(0); advance(200U);
  button(GPIOA, GPIO_PIN_4);
}
static unsigned count_sub(const char *hay, const char *needle)
{
  unsigned n = 0U;
  for (const char *p = strstr(hay, needle); p != NULL; p = strstr(p + 1, needle)) n++;
  return n;
}
static int lcd_counter(const char *l2)   /* 2-digit counter in columns 14-15, -1 if none */
{
  if (strlen(l2) != 16U || l2[14] < '0' || l2[14] > '9' || l2[15] < '0' || l2[15] > '9')
    return -1;
  return (l2[14] - '0') * 10 + (l2[15] - '0');
}
static void monitor_on(void)
{
  arm_car();
  advance(2100U);
}
static void door_ready(void) { advance(DOOR_CLOSE_WAIT_MS + 100U); }
static void arm_temp_point(void)
{
  seat_c = 30.0f;                 /* cabin stays at 25 C */
  advance(16000U);
}
static void arm_level1_ir_pir(void)
{
  g.pir_ready = 1U;
  ir_rear(1);
  advance(3200U);
  pir_edge();
}

int main(void)
{
  char l1[24], l2[24];

  fixture_csr(3U | RCC_CSR_IWDGRSTF | RCC_CSR_PORRSTF);
  check("reset cause logged from RCC CSR",
        strstr(log_text, "BOOT reset cause: IWDG|POR") != NULL);
  check("reset flags cleared with RMVF", (audit_rcc.CSR & RCC_CSR_RMVF) != 0U);

  /* ---- Boot and basic I/O --------------------------------------------- */
  fixture();
  check("boot OFF and UNLOCKED", !g.engine_on && !g.car_locked);
  check("boot servo released", g.servo_deg == SERVO_OPEN_DEG);
  outputs_servo_deg(0U);
  check("servo 0 deg uses 1000 us", audit_tim3.CCR1 == SERVO_MIN_US);
  outputs_servo_deg(SERVO_MAX_DEG);
  check("servo 180 deg uses 2000 us",
        audit_tim3.CCR1 == SERVO_MIN_US + SERVO_SPAN_US);
  outputs_servo_deg(SERVO_OPEN_DEG);
  check("boot door closed starts 5 s wait", g.door_open == 0U && g.door_wait == 1U);
  check("boot alarms clear", g.heat_alarm_level == 0U && !g.cabin_hot_alarm);
  check("boot PIR not warm yet", !g.pir_ready);
  check("TIM3 PWM 50 Hz enabled on CH1", audit_tim3.PSC == 71U &&
        audit_tim3.ARR == 19999U && (audit_tim3.CCER & TIM_CCER_CC1E));
  check_one_led("boot exactly one green LED");
  check("DS conversion is asynchronous", ds_starts == 1U && ds_reads == 0U);
  set_pin(GPIOA, GPIO_PIN_4, 0);
  advance(40U);
  check("PA4 handled during DS conversion", g.engine_on && ds_reads == 0U);
  set_pin(GPIOA, GPIO_PIN_4, 1);
  advance(60U);
  check("DS result read after conversion time", ds_reads == 1U);

  fixture();
  g.temp_c = 25.0f; g.temp_valid = 1U;
  g.seat_temp_c = 25.0f; g.seat_valid = 1U;
  outputs_debug_lcd_lines(l1, l2);
  check("LCD line 1 no suffix when both sensors valid",
        strstr(l1, "!S") == NULL && strstr(l1, "!D") == NULL);
  g.temp_valid = 0U;
  outputs_debug_lcd_lines(l1, l2);
  check("LCD line 1 marks invalid DHT11 with !D",
        strstr(l1, "!D") != NULL && strlen(l1) <= 16U);
  g.temp_valid = 1U; g.temp_c = -55.0f; g.seat_valid = 0U;
  outputs_debug_lcd_lines(l1, l2);
  check("LCD line 1 marks invalid DS18B20 with !S and fits 16 chars",
        strstr(l1, "!S") != NULL && strlen(l1) <= 16U);
  g.temp_valid = 0U;
  outputs_debug_lcd_lines(l1, l2);
  check("LCD line 1 shows both suffixes within 16 chars",
        strstr(l1, "!S") != NULL && strstr(l1, "!D") != NULL &&
        strlen(l1) <= 16U);

  fixture();
  ds_done = 0U;
  advance(110U);
  check("DS result waits for conversion done", ds_reads == 0U);
  ds_done = 1U;
  advance(10U);
  check("DS result read when done bit arrives", ds_reads == 1U && g.seat_valid);

  fixture();
  ds_done = 0U;
  advance(1000U);
  check("DS conversion timeout sets error 3",
        ds_reads == 1U && ds18b20_error == 3U && !g.seat_valid);

  /* ---- PA2 LOCK/UNLOCK toggle (unchanged) ------------------------------- */
  fixture();
  lock_only();
  check("PA2 locks the car", g.car_locked);
  check("PA2 lock does not move servo (LOCK_DRIVES_SERVO=0)",
        g.servo_deg == SERVO_OPEN_DEG);
  button(GPIOA, GPIO_PIN_2);
  check("PA2 unlocks the car", !g.car_locked && g.servo_deg == SERVO_OPEN_DEG);

  fixture();
  set_pin(GPIOA, GPIO_PIN_2, 0);
  advance(500U);
  check("held PA2 produces one lock event", g.car_locked);
  set_pin(GPIOA, GPIO_PIN_2, 1);
  advance(100U);
  check("released PA2 does not unlock", g.car_locked);

  fixture();
  set_pin(GPIOA, GPIO_PIN_2, 0); advance(20U); set_pin(GPIOA, GPIO_PIN_2, 1); advance(100U);
  check("PA2 glitch shorter than debounce is ignored", !g.car_locked);
  set_pin(GPIOA, GPIO_PIN_2, 0); advance(10U); set_pin(GPIOA, GPIO_PIN_2, 1); advance(10U);
  set_pin(GPIOA, GPIO_PIN_2, 0); advance(10U); set_pin(GPIOA, GPIO_PIN_2, 1); advance(10U);
  set_pin(GPIOA, GPIO_PIN_2, 0); advance(100U); set_pin(GPIOA, GPIO_PIN_2, 1); advance(100U);
  check("PA2 contact bounce gives exactly one lock", g.car_locked);

  /* ---- PA5 = rear-seat CONFIRM only ------------------------------------- */
  fixture();
  reminder_pending();
  check("PA5 test setup: reminder pending, car unlocked",
        g.reminder_active && !g.car_locked && !g.holdoff_active);
  button(GPIOA, GPIO_PIN_5);
  check("PA5 records the confirmation", !g.reminder_active && g.holdoff_active);
  check("PA5 does not lock the car", !g.car_locked && !g.seq_armed);
  check("PA5 does not move the servo",
        g.servo_deg == SERVO_OPEN_DEG && audit_tim3.CCR1 ==
        SERVO_MIN_US + ((uint32_t)SERVO_OPEN_DEG * SERVO_SPAN_US) / SERVO_MAX_DEG);
  check("PA5 confirmation is logged once", count_text("confirmed by PA5") == 1U);

  fixture();
  reminder_pending();
  lock_only();                                     /* locked, still unconfirmed */
  advance(100U);
  button(GPIOA, GPIO_PIN_5);
  check("PA5 while locked keeps the car locked", g.car_locked && g.seq_armed);
  button(GPIOA, GPIO_PIN_2);
  check("PA2 can still unlock after a PA5 confirmation", !g.car_locked);

  fixture();
  button(GPIOA, GPIO_PIN_5);
  check("PA5 without a pending reminder is ignored",
        !g.holdoff_active && !g.car_locked && g.servo_deg == SERVO_OPEN_DEG &&
        count_text("PA5 ignored") == 1U);
  lock_only();
  button(GPIOA, GPIO_PIN_5);
  check("PA5 ignored does not unlock a locked car", g.car_locked && !g.holdoff_active);

  fixture();
  arm_car();
  advance(2100U);
  check("PA5 test setup: monitoring without reminder", g.monitoring);
  button(GPIOA, GPIO_PIN_5);
  check("PA5 does not disturb monitoring when no reminder", g.monitoring && !g.holdoff_active);

  /* ---- PA2 must never act as the confirmation --------------------------- */
  fixture();
  reminder_pending();
  lock_only();
  check("PA2 LOCK does not confirm the reminder",
        g.car_locked && g.reminder_active && !g.holdoff_active);
  check("PA2 LOCK logs no confirmation", count_text("confirmed by") == 0U);
  button(GPIOA, GPIO_PIN_2);
  check("PA2 UNLOCK does not confirm the reminder",
        !g.car_locked && g.reminder_active && !g.holdoff_active);
  advance(2500U);
  check("reminder is not left confirmed by PA2 only", !g.holdoff_active && !g.monitoring);

  /* ---- PA5 debounce and hold behaviour ----------------------------------- */
  fixture();
  reminder_pending();
  set_pin(GPIOA, GPIO_PIN_5, 0); advance(20U); set_pin(GPIOA, GPIO_PIN_5, 1); advance(100U);
  check("PA5 glitch shorter than debounce is ignored", g.reminder_active && !g.holdoff_active);
  set_pin(GPIOA, GPIO_PIN_5, 0); advance(10U); set_pin(GPIOA, GPIO_PIN_5, 1); advance(10U);
  set_pin(GPIOA, GPIO_PIN_5, 0); advance(10U); set_pin(GPIOA, GPIO_PIN_5, 1); advance(10U);
  check("PA5 contact bounce does not confirm", g.reminder_active && !g.holdoff_active);
  set_pin(GPIOA, GPIO_PIN_5, 0); advance(100U);
  check("PA5 stable press confirms", !g.reminder_active && g.holdoff_active);
  set_pin(GPIOA, GPIO_PIN_5, 1); advance(100U);
  check("PA5 release produces no second event",
        g.holdoff_active && count_text("PA5 ignored") == 0U);

  fixture();
  reminder_pending();
  set_pin(GPIOA, GPIO_PIN_5, 0);
  advance(500U);
  check("held PA5 produces one confirmation", g.holdoff_active &&
        count_text("confirmed by PA5") == 1U && count_text("PA5 ignored") == 0U);
  set_pin(GPIOA, GPIO_PIN_5, 1);
  advance(100U);

  fixture();
  reminder_pending();
  set_pin(GPIOA, GPIO_PIN_5, 0);                   /* first confirmation */
  advance(100U);
  set_pin(GPIOA, GPIO_PIN_5, 1); advance(100U);
  advance(3000U);
  button(GPIOA, GPIO_PIN_5);
  check("second PA5 press during hold-off does not restart the timer",
        g.holdoff_active && (uint32_t)(now_ms - g.holdoff_start_ms) >= 3000U);

  fixture();
  reminder_pending();
  set_pin(GPIOA, GPIO_PIN_2, 0); set_pin(GPIOA, GPIO_PIN_5, 0);
  advance(100U);
  set_pin(GPIOA, GPIO_PIN_2, 1); set_pin(GPIOA, GPIO_PIN_5, 1);
  advance(100U);
  check("PA2 and PA5 pressed together act independently: one lock, one confirm",
        g.car_locked && g.holdoff_active && !g.reminder_active &&
        count_text("LOCK engaged") == 1U && count_text("confirmed by PA5") == 1U);

  /* ---- PA5 hold-off timing uses HAL_GetTick, exactly 10 s ----------------- */
  fixture();
  reminder_pending();
  lock_only();
  advance(100U);
  button(GPIOA, GPIO_PIN_5);
  {
    uint32_t t0 = g.holdoff_start_ms;
    advance(9800U);
    check("hold-off still active just before 10 s", g.holdoff_active &&
          (uint32_t)(now_ms - t0) < CHECK_HOLDOFF_MS && !g.monitoring);
    advance(300U);
    check("hold-off ends at 10 s", !g.holdoff_active &&
          (uint32_t)(now_ms - t0) >= CHECK_HOLDOFF_MS);
  }

  /* ---- Monitoring eligibility ----------------------------------------- */
  fixture();
  button(GPIOA, GPIO_PIN_4);                       /* ENGINE ON */
  lock_only();                                     /* LOCK while engine is ON */
  advance(3000U);
  check("LOCK is ignored while engine is ON", !g.car_locked && !g.monitoring);
  button(GPIOA, GPIO_PIN_4);                       /* ENGINE OFF */
  ir_front(1);
  lock_only();                                     /* LOCK after OFF */
  advance(3000U);
  check("occupied driver seat blocks monitoring", g.seq_armed && !g.monitoring);
  ir_front(0);
  advance(3000U);
  check("empty driver for 2 s starts monitoring", g.monitoring);

  /* ---- Door wait and PIR edge rules ----------------------------------- */
  fixture();
  monitor_on();
  g.pir_ready = 1U;
  door_open(); door_close();                       /* restart the 5 s door wait */
  ir_rear(1);
  advance(3200U);
  check("IR2 cannot score during door wait", !g.ir_point);
  pir(1);
  advance(150U);
  check("PIR cannot score during door wait", !g.pir_point);
  pir(0);
  advance(150U);
  door_ready();
  advance(3200U);
  check("IR2 continuous 3 s scores after door wait", g.ir_point);

  fixture();
  monitor_on();
  door_ready();
  g.pir_ready = 1U;
  pir_edge();
  check("PIR edge without IR2 gives no heat alarm", g.pir_point &&
        g.heat_alarm_level == 0U && !g.cabin_hot_alarm);

  /* ---- Level 1: IR2 + PIR --------------------------------------------- */
  fixture();
  monitor_on();
  door_ready();
  arm_level1_ir_pir();
  check("IR2 + PIR gives level 1", g.ir_point && g.pir_point &&
        g.heat_alarm_level == 1U && g.state == ST_HEAT_L1);
  check("level 1 logged separately", strstr(log_text, "ALERT HEAT L1") != NULL);
  outputs_update_alarm(now_ms);
  check("level 1 has no local alarm: red LED off, yellow monitoring LED on",
        !output(GPIOB, GPIO_PIN_14) && output(GPIOB, GPIO_PIN_13));
  outputs_debug_lcd_lines(l1, l2);
  check("level 1 has no LCD alarm text", strcmp(l2, "DANG GIAM SAT") == 0);
  g.heat_alarm_ms = now_ms;
  outputs_update_alarm(now_ms);
  check("level 1 buzzer stays silent", !output(GPIOB, GPIO_PIN_15));
  outputs_update_alarm(now_ms + BUZZER_PERIOD_MS);
  check("level 1 buzzer stays silent later", !output(GPIOB, GPIO_PIN_15));
  check("level 1 sends exactly one Bluetooth notification",
        count_sub(bt_text, "CANH BAO L1") == 1U && strstr(bt_text, "(IR2+PIR)") != NULL &&
        bt_text[strlen(bt_text) - 1U] == '\n');
  check("Bluetooth send is logged on UART1", strstr(log_text, "BT sent: CANH BAO L1") != NULL);
  advance(5000U);
  check("level 1 does not repeat the Bluetooth message while latched",
        g.heat_alarm_level == 1U && count_sub(bt_text, "CANH BAO L1") == 1U);
  button(GPIOA, GPIO_PIN_2);                       /* UNLOCK clears the alarm */
  check("UNLOCK clears level 1 and sends nothing more",
        g.heat_alarm_level == 0U && count_sub(bt_text, "CANH BAO L1") == 1U);
  lock_only();                                     /* trip_done is kept: arms again */
  advance(2100U);
  door_ready();
  ir_rear(0); advance(300U);
  arm_level1_ir_pir();
  check("a new level 1 episode sends a new Bluetooth message",
        g.heat_alarm_level == 1U && count_sub(bt_text, "CANH BAO L1") == 2U);

  /* ---- Bluetooth repetition: L2 every 5 s, L3 every 2 s ----------------- */
  fixture();
  monitor_on();
  door_ready();
  arm_temp_point();
  ir_rear(1);
  advance(3200U);                                  /* level 1 */
  g.pir_ready = 1U;
  pir_edge();                                      /* level 2 */
  check("repeat test setup: level 2", g.heat_alarm_level == 2U &&
        count_sub(bt_text, "CANH BAO L2") == 1U);
  advance(4700U);
  check("level 2 message does not repeat before 5 s", count_sub(bt_text, "CANH BAO L2") == 1U);
  advance(500U);
  check("level 2 message repeats after 5 s", count_sub(bt_text, "CANH BAO L2") == 2U);
  advance(5000U);
  check("level 2 message keeps repeating every 5 s", count_sub(bt_text, "CANH BAO L2") == 3U);
  check("level 2 repetition never resends level 1", count_sub(bt_text, "CANH BAO L1") == 1U);
  button(GPIOA, GPIO_PIN_2);                       /* UNLOCK clears the alarm */
  advance(12000U);
  check("level 2 Bluetooth stops after the alarm is cleared",
        count_sub(bt_text, "CANH BAO L2") == 3U);

  fixture();
  monitor_on();
  door_ready();
  ir_rear(1);
  advance(3200U);                                  /* IR2 point (L3 needs IR2) */
  cabin_c = 46.0f;
  advance(15100U);
  check("level 3 sends its Bluetooth message with the temperature",
        g.cabin_hot_alarm && count_sub(bt_text, "CANH BAO L3") >= 1U &&
        strstr(bt_text, "46.0C") != NULL);
  {
    unsigned n0 = count_sub(bt_text, "CANH BAO L3");
    advance(10000U);
    unsigned n3 = count_sub(bt_text, "CANH BAO L3") - n0;
    check("level 3 repeats about every 2 s (5 messages in 10 s)", n3 >= 4U && n3 <= 6U);
    check("level 3 repeats faster than level 2 would (> 2 in 10 s)", n3 > 3U);
  }
  cabin_c = 41.0f;
  advance(5100U);
  {
    unsigned n = count_sub(bt_text, "CANH BAO L3");
    check("cabin alarm cleared", !g.cabin_hot_alarm);
    advance(10000U);
    check("level 3 Bluetooth stops once L3 clears", count_sub(bt_text, "CANH BAO L3") == n);
  }

  /* ---- Level 1: IR2 + TEMP, then upgrade to level 2 ------------------- */
  fixture();
  monitor_on();
  door_ready();
  arm_temp_point();
  check("three fresh temperature pairs score", g.temp_point);
  ir_rear(1);
  advance(3200U);
  check("IR2 + TEMP gives level 1", g.ir_point && g.temp_point &&
        g.heat_alarm_level == 1U && g.state == ST_HEAT_L1);
  check("level 1 via TEMP names TEMP in the Bluetooth message",
        count_sub(bt_text, "CANH BAO L1") == 1U && strstr(bt_text, "(IR2+TEMP)") != NULL);
  outputs_update_alarm(now_ms);
  check("level 1 via TEMP is silent locally", !output(GPIOB, GPIO_PIN_14) &&
        !output(GPIOB, GPIO_PIN_15));
  g.pir_ready = 1U;
  pir_edge();
  check("extra PIR upgrades level 1 to level 2", g.heat_alarm_level == 2U &&
        g.state == ST_HEAT_L2);
  check("level 2 upgrade logged", strstr(log_text, "ALERT HEAT L2 upgrade") != NULL);
  check("level 2 upgrade sends no extra Bluetooth message",
        count_sub(bt_text, "CANH BAO L1") == 1U);
  check("level 2 sends its Bluetooth message immediately",
        count_sub(bt_text, "CANH BAO L2") == 1U && strstr(bt_text, "(IR2+PIR+TEMP)") != NULL);
  outputs_update_alarm(now_ms);
  check("level 2 still uses solid red LED", output(GPIOB, GPIO_PIN_14) && !output(GPIOB, GPIO_PIN_13));
  outputs_debug_lcd_lines(l1, l2);
  check("level 2 LCD text", strcmp(l2, "VAT NHIET MUC 2") == 0);
  g.heat_alarm_ms = now_ms;
  outputs_update_alarm(now_ms);
  check("level 2 buzzer starts its faster pattern", output(GPIOB, GPIO_PIN_15));
  outputs_update_alarm(now_ms + BUZZER_ON_MS + 10U);
  check("level 2 buzzer has a quiet gap", !output(GPIOB, GPIO_PIN_15));
  outputs_update_alarm(now_ms + BUZZER_L2_PERIOD_MS);
  check("level 2 buzzer repeats after 250 ms", output(GPIOB, GPIO_PIN_15));
  outputs_update_alarm(now_ms + BUZZER_PERIOD_MS - 10U);
  check("level 2 is not using the 500 ms level-1 period",
        !output(GPIOB, GPIO_PIN_15));

  ir_rear(0); pir(0);
  {
    unsigned ds_before = ds_starts;
    advance(10000U);
    check("no automatic downgrade inside monitoring", g.heat_alarm_level == 2U &&
          g.state == ST_HEAT_L2);
    check("DS18B20 keeps sampling while PIR active", ds_starts >= ds_before + 2U);
  }

  ir_rear(1);
  advance(3200U);                                  /* L3 needs IR2 evidence */
  cabin_c = 46.0f;
  advance(15100U);
  check("cabin heat takes priority over object level 2", g.cabin_hot_alarm &&
        g.heat_alarm_level == 2U && g.state == ST_CABIN_HOT);
  outputs_debug_lcd_lines(l1, l2);
  check("cabin heat LCD priority over level 2", strcmp(l2, "NHIET DO CAO") == 0);
  cabin_c = 41.0f;
  advance(5100U);
  check("output falls back to object level 2", !g.cabin_hot_alarm &&
        g.heat_alarm_level == 2U && g.state == ST_HEAT_L2);
  outputs_debug_lcd_lines(l1, l2);
  check("level 2 LCD restored after cabin clears",
        strcmp(l2, "VAT NHIET MUC 2") == 0);

  /* ---- PIR + TEMP without IR2 is not a heat alarm --------------------- */
  fixture();
  monitor_on();
  door_ready();
  g.pir_ready = 1U;
  arm_temp_point();
  pir_edge();
  check("PIR + TEMP without IR2 does not alarm", g.pir_point && g.temp_point &&
        g.heat_alarm_level == 0U && g.state != ST_HEAT_L1 &&
        g.state != ST_HEAT_L2);

  /* ---- Object alarm resets when monitoring ends ----------------------- */
  fixture();
  monitor_on();
  door_ready();
  arm_level1_ir_pir();
  check("level 1 active before driver returns", g.heat_alarm_level == 1U);
  ir_front(1);
  advance(200U);
  check("short IR1 noise does not clear object alarm",
        g.monitoring && !g.driver_present && g.heat_alarm_level == 1U);
  ir_front(0);
  advance(200U);
  check("short IR1 noise recovery keeps object alarm",
        g.monitoring && !g.driver_present && g.heat_alarm_level == 1U);
  ir_front(1);
  advance(1600U);
  check("IR1 occupied for 1.5 s stops monitoring and resets alarm",
        !g.monitoring && g.driver_present && g.heat_alarm_level == 0U &&
        g.state == ST_NORMAL);

  /* ---- Cabin overheat: 3 consecutive samples, hysteresis -------------- */
  fixture();
  monitor_on();
  door_ready();
  cabin_c = 46.0f;
  advance(20100U);
  check("hot cabin WITHOUT IR2 never latches L3", !g.cabin_hot_alarm &&
        g.cabin_hot_count == 0U && g.state != ST_CABIN_HOT);
  ir_rear(1);
  advance(3200U);                                  /* IR2 point reached */
  cabin_c = 44.0f;
  {                                                /* align to a sample, restart history */
    uint32_t seq = g.temp_pair_seq;
    while (g.temp_pair_seq == seq) advance(100U);
  }
  cabin_c = 46.0f;
  advance(11000U);                                 /* two hot samples with IR2 */
  check("two hot samples are not enough", !g.cabin_hot_alarm && g.cabin_hot_count == 2U);
  cabin_c = 44.0f;
  advance(5100U);
  check("sample below trigger resets hot count", !g.cabin_hot_alarm &&
        g.cabin_hot_count == 0U);
  cabin_c = 46.0f;
  advance(15100U);
  check("three consecutive hot samples latch cabin alarm", g.cabin_hot_alarm &&
        g.state == ST_CABIN_HOT);
  check("cabin hot logged separately", strstr(log_text, "ALERT CABIN HOT") != NULL);
  outputs_debug_lcd_lines(l1, l2);
  check("cabin hot LCD text", strcmp(l2, "NHIET DO CAO") == 0);
  outputs_update_alarm(g.cabin_hot_ms);
  check("cabin hot buzzer continuous", output(GPIOB, GPIO_PIN_15));
  check("cabin hot red LED on phase", output(GPIOB, GPIO_PIN_14));
  outputs_update_alarm(g.cabin_hot_ms + HOT_LED_BLINK_MS);
  check("cabin hot red LED blinks off", !output(GPIOB, GPIO_PIN_14));
  cabin_c = 43.0f;
  advance(5100U);
  check("43 C keeps latched cabin alarm", g.cabin_hot_alarm);
  cabin_c = 41.0f;
  advance(5100U);
  check("41 C clears cabin alarm", !g.cabin_hot_alarm && g.cabin_hot_count == 0U);

  /* ---- Simultaneous branches and output priority ---------------------- */
  fixture();
  monitor_on();
  door_ready();
  arm_temp_point();
  ir_rear(1);
  advance(3200U);
  check("object level 1 before cabin heat", g.heat_alarm_level == 1U);
  cabin_c = 46.0f;
  advance(15100U);
  check("object and cabin alarms coexist", g.heat_alarm_level == 1U &&
        g.cabin_hot_alarm && g.state == ST_CABIN_HOT);
  outputs_debug_lcd_lines(l1, l2);
  check("cabin heat has LCD priority", strcmp(l2, "NHIET DO CAO") == 0);
  outputs_update_alarm(g.cabin_hot_ms);
  check("cabin heat has buzzer priority", output(GPIOB, GPIO_PIN_15));
  check("both alarm events logged", strstr(log_text, "ALERT HEAT L1") != NULL &&
        strstr(log_text, "ALERT CABIN HOT") != NULL);
  cabin_c = 41.0f;
  advance(5100U);
  check("cabin alarm clears while object alarm stays", !g.cabin_hot_alarm &&
        g.heat_alarm_level == 1U && g.state == ST_HEAT_L1);
  outputs_debug_lcd_lines(l1, l2);
  check("output falls back to quiet monitoring after cabin alarm clears (L1 is phone-only)",
        strcmp(l2, "DANG GIAM SAT") == 0);
  outputs_update_alarm(now_ms);
  check("no local alarm output after cabin alarm clears", !output(GPIOB, GPIO_PIN_14) &&
        !output(GPIOB, GPIO_PIN_15));

  /* ---- IR1 suspends cabin heat; fresh samples needed after resume ----- */
  fixture();
  monitor_on();
  door_ready();
  ir_rear(1);
  advance(3200U);                                  /* L3 needs IR2 */
  cabin_c = 46.0f;
  advance(15100U);
  check("cabin hot active before driver appears", g.cabin_hot_alarm);
  ir_front(1);
  advance(1600U);
  check("IR1 for 1.5 s suspends cabin heat and monitoring",
        !g.monitoring && g.driver_present && !g.cabin_hot_alarm);
  {
    unsigned before = dht_reads;
    advance(6000U);
    check("DHT11 keeps sampling while hot alarm suspended", dht_reads > before);
    check("samples while suspended do not latch hot alarm", !g.cabin_hot_alarm);
  }
  ir_front(0);
  advance(3200U);
  check("monitoring restarts with fresh hot history", g.monitoring &&
        !g.cabin_hot_alarm && g.cabin_hot_count == 0U);
  advance(15100U);
  check("three new samples re-latch cabin heat", g.cabin_hot_alarm);

  /* ---- Door events still clear rear evidence and restart wait --------- */
  fixture();
  monitor_on();
  door_ready();
  ir_rear(1);
  advance(3200U);
  check("IR2 scored before door open", g.ir_point);
  door_open();
  check("door open clears IR2 evidence", !g.ir_point && g.door_open && !g.door_wait);
  door_close();
  check("door close restarts 5 s wait", g.door_wait && !g.door_open);

  /* ---- Trip-cycle gate: ENGINE ON -> trip -> OFF -> LOCK ------------- */
  fixture();
  lock_only();
  advance(3000U);
  check("LOCK without a trip cycle is not armed", g.car_locked && !g.seq_armed &&
        !g.monitoring);
  advance(50000U);
  g.pir_ready = 1U;
  ir_rear(1);
  pir_edge();
  advance(4000U);
  check("no heat alarm without ENGINE ON->OFF->LOCK", !g.monitoring &&
        g.heat_alarm_level == 0U && !g.cabin_hot_alarm && !output(GPIOB, GPIO_PIN_15));

  fixture();
  button(GPIOA, GPIO_PIN_4);
  button(GPIOA, GPIO_PIN_4);
  advance(3000U);
  check("ENGINE ON->OFF alone does not start monitoring", g.trip_done && !g.monitoring);
  lock_only();
  advance(2100U);
  check("ENGINE ON->OFF->LOCK starts monitoring", g.trip_done && g.seq_armed && g.monitoring);

  fixture();
  button(GPIOA, GPIO_PIN_2);                       /* LOCK first */
  button(GPIOA, GPIO_PIN_4);                       /* ENGINE ON: auto-unlock */
  check("ENGINE ON auto-unlocks a locked car", g.engine_on && !g.car_locked && !g.trip_done);
  button(GPIOA, GPIO_PIN_4);                       /* ENGINE OFF */
  advance(3000U);
  check("OFF alone after auto-unlock gives no monitoring", !g.car_locked && !g.monitoring);

  fixture();
  arm_car();
  advance(2100U);
  check("armed monitoring running", g.monitoring);
  button(GPIOA, GPIO_PIN_2);                       /* UNLOCK */
  advance(200U);
  check("UNLOCK stops monitoring and disarms", !g.monitoring && !g.seq_armed && g.trip_done);
  button(GPIOA, GPIO_PIN_2);                       /* LOCK again, no new trip */
  advance(2100U);
  check("re-LOCK after OFF re-arms without a new trip", g.seq_armed && g.monitoring);
  button(GPIOA, GPIO_PIN_4);                       /* ENGINE ON again */
  check("new ENGINE ON clears the trip gate", !g.trip_done && !g.seq_armed && !g.monitoring);

  /* ---- Trip-end rear-seat reminder, PA5 confirm, 10 s hold-off -------- */
  fixture();
  door_open(); door_close();                       /* door cycle while ENGINE is OFF */
  advance(DOOR_CLOSE_WAIT_MS + 100U);              /* door stable for 5 s */
  button(GPIOA, GPIO_PIN_4);                       /* ENGINE ON */
  ir_rear(1); advance(200U); ir_rear(0); advance(200U);
  button(GPIOA, GPIO_PIN_4);                       /* ENGINE OFF */
  check("door cycle in OFF + IR2 after 5 s wait gives reminder", g.reminder_active &&
        strstr(log_text, "REMINDER") != NULL);
  check("reminder buzzer beeps exactly 3 times", count_beeps(1500U) == REMINDER_BEEP_COUNT);
  check("reminder buzzer stays quiet after the 3 beeps", !output(GPIOB, GPIO_PIN_15));
  advance(1100U);
  outputs_debug_lcd_lines(l1, l2);
  check("reminder LCD text", strcmp(l1, "Luu y kiem tra") == 0 && strcmp(l2, "ghe sau") == 0);
  cabin_c = 46.0f;
  button(GPIOA, GPIO_PIN_5);                       /* PA5 = rear seat checked */
  check("PA5 confirms reminder and starts hold-off", !g.reminder_active &&
        g.holdoff_active && !g.car_locked && !g.monitoring);
  button(GPIOA, GPIO_PIN_2);                       /* PA2 = LOCK only */
  check("PA2 then locks the car, hold-off keeps running", g.car_locked &&
        g.holdoff_active && !g.monitoring);
  advance(9000U);
  check("monitoring and alerts postponed during the 10 s", g.holdoff_active &&
        !g.monitoring && !g.cabin_hot_alarm && g.heat_alarm_level == 0U);
  advance(1500U);
  check("hold-off ends after 10 s", !g.holdoff_active);
  advance(2100U);
  check("monitoring re-enabled after hold-off", g.monitoring);
  ir_rear(1);
  advance(3200U);                                  /* L3 needs IR2 evidence */
  advance(15100U);
  check("existing cabin-heat logic runs again after hold-off", g.cabin_hot_alarm);

  fixture();
  door_open(); door_close(); advance(DOOR_CLOSE_WAIT_MS + 100U);
  button(GPIOA, GPIO_PIN_4);
  button(GPIOA, GPIO_PIN_4);
  check("door cycle alone gives no reminder", !g.reminder_active);

  fixture();
  advance(DOOR_CLOSE_WAIT_MS + 100U);
  button(GPIOA, GPIO_PIN_4);
  ir_rear(1); advance(200U); ir_rear(0); advance(200U);
  button(GPIOA, GPIO_PIN_4);
  check("IR2 alone gives no reminder", !g.reminder_active);

  fixture();
  door_open(); door_close();                       /* 5 s wait only just started */
  ir_rear(1); advance(200U); ir_rear(0); advance(200U);
  button(GPIOA, GPIO_PIN_4);
  button(GPIOA, GPIO_PIN_4);
  check("IR2 inside the 5 s post-close wait is not counted",
        !g.reminder_active && !g.trip_ir2_seen);

  fixture();
  door_open(); door_close(); advance(DOOR_CLOSE_WAIT_MS + 100U);
  ir_rear(1); advance(200U); ir_rear(0); advance(200U);   /* IR2 before ENGINE ON */
  button(GPIOA, GPIO_PIN_4);
  button(GPIOA, GPIO_PIN_4);
  check("IR2 after the 5 s wait counts even before ENGINE ON", g.reminder_active);

  fixture();
  button(GPIOA, GPIO_PIN_4);                       /* ENGINE ON first */
  door_open(); door_close(); advance(DOOR_CLOSE_WAIT_MS + 100U);
  ir_rear(1); advance(200U); ir_rear(0); advance(200U);
  button(GPIOA, GPIO_PIN_4);
  check("door cycle while ENGINE is ON does not count", !g.reminder_active);

  fixture();
  door_open();                                     /* door still open at ENGINE ON */
  button(GPIOA, GPIO_PIN_4);
  door_close(); advance(DOOR_CLOSE_WAIT_MS + 100U);
  ir_rear(1); advance(200U); ir_rear(0); advance(200U);
  button(GPIOA, GPIO_PIN_4);
  check("half cycle at ENGINE ON closed during the trip does not count",
        !g.reminder_active);

  fixture();
  door_open(); door_close(); advance(DOOR_CLOSE_WAIT_MS + 100U);
  ir_rear(1); advance(200U); ir_rear(0); advance(200U);
  door_open(); door_close(); advance(200U);        /* reopened: old IR2 evidence void */
  button(GPIOA, GPIO_PIN_4);
  button(GPIOA, GPIO_PIN_4);
  check("re-opening the door in OFF clears earlier IR2 evidence", !g.reminder_active);

  fixture();
  door_open();                                     /* door still open when ENGINE OFF */
  button(GPIOA, GPIO_PIN_4);
  ir_rear(1); advance(200U); ir_rear(0); advance(200U);
  button(GPIOA, GPIO_PIN_4);
  check("door still open at ENGINE OFF gives no reminder", !g.reminder_active);

  fixture();
  advance(DOOR_CLOSE_WAIT_MS + 100U);
  button(GPIOA, GPIO_PIN_4);
  g.pir_ready = 1U; pir_edge(); seat_c = 40.0f; cabin_c = 30.0f; advance(6000U);
  button(GPIOA, GPIO_PIN_4);
  check("PIR and DS18B20 do not create a reminder", !g.reminder_active);

  fixture();
  reminder_pending();
  button(GPIOA, GPIO_PIN_4);                       /* new ENGINE ON voids the reminder */
  check("new ENGINE ON clears the reminder", !g.reminder_active);
  button(GPIOA, GPIO_PIN_4);                       /* trip with no new door cycle */
  check("evidence is cleared at ENGINE OFF: no repeat reminder without a new cycle",
        !g.reminder_active && !g.trip_door_seen && !g.trip_ir2_seen);

  fixture();
  arm_car();
  check("LOCK without reminder starts no hold-off", g.car_locked && !g.holdoff_active);
  advance(2100U);
  check("monitoring starts normally without reminder", g.monitoring);

  /* ---- ENGINE ON stops monitoring and clears alarms ------------------ */
  fixture();
  monitor_on();
  door_ready();
  arm_level1_ir_pir();
  check("object alarm active before ENGINE ON", g.heat_alarm_level == 1U);
  button(GPIOA, GPIO_PIN_4);
  check("ENGINE ON stops monitoring and clears object alarm",
        g.engine_on && !g.monitoring && g.heat_alarm_level == 0U &&
        g.state == ST_NORMAL);

  /* ---- Rear door open too long: low-priority warning ------------------ */
  fixture();
  monitor_on();
  door_open();
  advance(DOOR_OPEN_WARN_MS - 1000U);
  outputs_debug_lcd_lines(l1, l2);
  check("door open warning waits for threshold",
        strcmp(l2, "CUA SAU DA MO") == 0);
  {
    unsigned before = count_text("DOOR open too long");
    int saw_lcd = 0, saw_beep = 0;
    for (unsigned i = 0; i < 2000U; i++) {
      advance(10U);
      outputs_debug_lcd_lines(l1, l2);
      if (strcmp(l2, "CUA SAU MO LAU") == 0) {
        saw_lcd = 1;
        if (output(GPIOB, GPIO_PIN_15)) saw_beep = 1;
      }
    }
    check("door open too long shows LCD warning", saw_lcd);
    check("door open too long beeps periodically", saw_beep);
    check("door open too long logs once",
          count_text("DOOR open too long") == before + 1U);
  }
  check("door open warning adds no rear evidence",
        !g.ir_point && !g.pir_point && g.heat_alarm_level == 0U);
  g.heat_alarm_level = 2U;
  outputs_debug_lcd_lines(l1, l2);
  check("object L2 alarm overrides door-open warning",
        strcmp(l2, "VAT NHIET MUC 2") == 0);
  g.heat_alarm_level = 0U;

  /* ---- UNLOCK clears both independent branches ------------------------ */
  fixture();
  monitor_on();
  door_ready();
  arm_temp_point();
  ir_rear(1);
  advance(3200U);
  cabin_c = 46.0f;
  advance(15100U);
  check("both branches active before unlock", g.heat_alarm_level >= 1U &&
        g.cabin_hot_alarm);
  button(GPIOA, GPIO_PIN_2);
  check("UNLOCK clears both branches", !g.car_locked && g.heat_alarm_level == 0U &&
        !g.cabin_hot_alarm && g.state == ST_NORMAL);

  /* ---- LCD status texts and the fixed 2-digit seconds counter ----------- */
  fixture();
  advance(DOOR_CLOSE_WAIT_MS + 100U);
  outputs_debug_lcd_lines(l1, l2);
  check("idle LCD shows SAN SANG without a counter",
        strcmp(l2, "SAN SANG") == 0 && lcd_counter(l2) < 0);
  door_open();
  outputs_debug_lcd_lines(l1, l2);
  check("LCD shows rear door opened", strcmp(l2, "CUA SAU DA MO") == 0);
  door_close();
  outputs_debug_lcd_lines(l1, l2);
  check("LCD shows rear door closed with the 5 s counter",
        strncmp(l2, "CUA DA DONG", 11U) == 0 && lcd_counter(l2) == 5 && l2[13] == ' ');
  advance(2000U);
  outputs_debug_lcd_lines(l1, l2);
  check("door-closed counter counts down", lcd_counter(l2) == 3);
  advance(3200U);
  outputs_debug_lcd_lines(l1, l2);
  check("door-closed text and counter disappear after 5 s",
        strcmp(l2, "SAN SANG") == 0 && lcd_counter(l2) < 0);

  fixture();
  reminder_pending();
  advance(1100U);
  outputs_debug_lcd_lines(l1, l2);
  check("reminder LCD has no counter", strcmp(l2, "ghe sau") == 0 && lcd_counter(l2) < 0);
  button(GPIOA, GPIO_PIN_5);
  outputs_debug_lcd_lines(l1, l2);
  check("LCD shows rear-seat check confirmed with 10 s counter",
        strcmp(l1, "Da xac nhan kiem") == 0 && strncmp(l2, "tra ghe sau", 11U) == 0 &&
        lcd_counter(l2) == 10);
  advance(4000U);
  outputs_debug_lcd_lines(l1, l2);
  check("confirmation counter counts down", lcd_counter(l2) >= 5 && lcd_counter(l2) <= 7);
  advance(6000U);
  outputs_debug_lcd_lines(l1, l2);
  check("LCD shows hold-off finished banner without counter",
        strcmp(l1, "Da het thoi gian") == 0 && strcmp(l2, "dung do") == 0);
  advance(LCD_BANNER_MS + 100U);
  outputs_debug_lcd_lines(l1, l2);
  check("hold-off finished banner expires", strstr(l1, "T=") == l1 && strcmp(l2, "SAN SANG") == 0);

  fixture();
  monitor_on();
  outputs_debug_lcd_lines(l1, l2);
  check("LCD shows monitoring and alerting started",
        strcmp(l1, "Bat dau giam sat") == 0 && strcmp(l2, "va canh bao") == 0);
  advance(LCD_BANNER_MS + 2500U);
  outputs_debug_lcd_lines(l1, l2);
  check("monitoring-start banner expires to DANG GIAM SAT",
        strcmp(l2, "DANG GIAM SAT") == 0 && lcd_counter(l2) < 0);
  door_open();
  outputs_debug_lcd_lines(l1, l2);
  check("door opened during monitoring shows CUA SAU DA MO", strcmp(l2, "CUA SAU DA MO") == 0);
  door_close();
  outputs_debug_lcd_lines(l1, l2);
  check("door closed during monitoring shows the 5 s counter",
        strncmp(l2, "CUA DA DONG", 11U) == 0 && lcd_counter(l2) == 5);

  fixture();
  monitor_on();
  button(GPIOA, GPIO_PIN_2);                       /* UNLOCK clears the banner */
  outputs_debug_lcd_lines(l1, l2);
  check("UNLOCK clears the monitoring-start banner", strcmp(l2, "va canh bao") != 0);

  fixture();
  monitor_on();
  door_ready();
  g.heat_alarm_level = 2U;
  outputs_debug_lcd_lines(l1, l2);
  check("alarm text keeps full width without counter",
        strcmp(l2, "VAT NHIET MUC 2") == 0 && lcd_counter(l2) < 0);

  printf("TOTAL: %u passed, %u failed\n", pass_n, fail_n);
  return fail_n ? 1 : 0;
}
