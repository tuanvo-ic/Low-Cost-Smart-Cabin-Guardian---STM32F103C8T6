#include "inputs.h"
#include "main.h"

typedef struct {
  uint8_t stable, raw_prev;
  uint32_t since_ms;
} debounced_t;

static debounced_t engine, lock_b, confirm_b, ir1_d, ir2_d, door_d;
static uint8_t ir1_high_tracking;
static uint32_t ir1_high_since_ms;

static uint8_t active_low(GPIO_TypeDef *port, uint16_t pin)
{
  return HAL_GPIO_ReadPin(port, pin) == GPIO_PIN_RESET;
}

static uint8_t door_is_open(void)
{
  return HAL_GPIO_ReadPin(PIN_DOOR_Port, PIN_DOOR_Pin) == DOOR_OPEN_LEVEL;
}

/* Returns 1 only on an accepted stable transition. */
static uint8_t update(debounced_t *d, uint8_t raw, uint32_t now_ms, uint32_t debounce_ms)
{
  if (raw != d->raw_prev) {
    d->raw_prev = raw;
    d->since_ms = now_ms;
  } else if (raw != d->stable && (uint32_t)(now_ms - d->since_ms) >= debounce_ms) {
    d->stable = raw;
    return 1U;
  }
  return 0U;
}

void inputs_init(void)
{
  engine = (debounced_t){0};
  lock_b = (debounced_t){0};
  confirm_b = (debounced_t){0};
  ir1_d = (debounced_t){0};
  ir2_d = (debounced_t){0};
  door_d = (debounced_t){0};

  /* Synchronise every input with the physical level at boot so a held button,
   * an occupied seat or an already-closed door cannot create a false event. */
  engine.stable = engine.raw_prev = active_low(PIN_ENGINE_Port, PIN_ENGINE_Pin);
  lock_b.stable = lock_b.raw_prev = active_low(PIN_LOCK_Port, PIN_LOCK_Pin);
  confirm_b.stable = confirm_b.raw_prev = active_low(PIN_CONFIRM_Port, PIN_CONFIRM_Pin);
  ir1_d.stable = ir1_d.raw_prev = active_low(PIN_IR1_Port, PIN_IR1_Pin);
  ir2_d.stable = ir2_d.raw_prev = active_low(PIN_IR2_Port, PIN_IR2_Pin);
  door_d.stable = door_d.raw_prev = door_is_open();

  g.ir1 = ir1_d.stable;
  g.ir2 = ir2_d.stable;
  g.driver_present = 0U;
  ir1_high_tracking = 0U;
  ir1_high_since_ms = 0U;
  if (g.ir1) {
    ir1_high_tracking = 1U;
    ir1_high_since_ms = HAL_GetTick();
  }
  g.door_open = door_d.stable;
  g.door_event = 0U;
  g.door_wait = 0U;
  g.pir_level = (HAL_GPIO_ReadPin(PIN_PIR_Port, PIN_PIR_Pin) == GPIO_PIN_SET);
  g.btn_engine_event = g.btn_lock_event = g.btn_confirm_event = 0U;
}

void inputs_task_10ms(uint32_t now_ms)
{
  if (update(&engine, active_low(PIN_ENGINE_Port, PIN_ENGINE_Pin), now_ms,
             INPUT_DEBOUNCE_MS) && engine.stable)
    g.btn_engine_event = 1U;

  if (update(&lock_b, active_low(PIN_LOCK_Port, PIN_LOCK_Pin), now_ms,
             INPUT_DEBOUNCE_MS) && lock_b.stable)
    g.btn_lock_event = 1U;

  if (update(&confirm_b, active_low(PIN_CONFIRM_Port, PIN_CONFIRM_Pin), now_ms,
             INPUT_DEBOUNCE_MS) && confirm_b.stable)
    g.btn_confirm_event = 1U;

  (void)update(&ir1_d, active_low(PIN_IR1_Port, PIN_IR1_Pin), now_ms,
               IR_DEBOUNCE_MS);
  (void)update(&ir2_d, active_low(PIN_IR2_Port, PIN_IR2_Pin), now_ms,
               IR_DEBOUNCE_MS);

  if (update(&door_d, door_is_open(), now_ms, DOOR_DEBOUNCE_MS)) {
    g.door_open = door_d.stable;
    g.door_event = 1U;
  } else {
    g.door_open = door_d.stable;
  }

  g.ir1 = ir1_d.stable;
  g.ir2 = ir2_d.stable;

  /* Short IR1 noise must not end monitoring or clear an alarm. Only a
   * continuous occupied level for DRIVER_RETURN_STABLE_MS qualifies as a
   * real driver return. The monitoring-entry rule still uses g.ir1 and the
   * separate 2 s empty interval in app_fsm.c. */
  if (g.ir1) {
    if (!ir1_high_tracking) {
      ir1_high_tracking = 1U;
      ir1_high_since_ms = now_ms;
    } else if ((uint32_t)(now_ms - ir1_high_since_ms) >=
               DRIVER_RETURN_STABLE_MS) {
      g.driver_present = 1U;
    }
  } else {
    ir1_high_tracking = 0U;
    g.driver_present = 0U;
  }
}

void inputs_task_100ms(uint32_t now_ms)
{
  (void)now_ms;
  g.pir_level = (HAL_GPIO_ReadPin(PIN_PIR_Port, PIN_PIR_Pin) == GPIO_PIN_SET);
}
