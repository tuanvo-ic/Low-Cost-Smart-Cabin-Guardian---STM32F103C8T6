#include "presence.h"
#include "log_uart.h"
#include "main.h"

static uint8_t pir_prev;

static void clear_rear_evidence(void)
{
  g.ir_point = 0U;
  g.pir_point = 0U;
  g.ir2_tracking = 0U;
}

void presence_init(void)
{
  pir_prev = 0U;
  g.pir_ready = 0U;
  g.door_wait = 0U;
  g.door_closed_ms = 0U;
  presence_end();

  /* Boot synchronisation: if the rear door is already closed, treat that as a
   * close event and start the 5 s wait immediately. PIR warm-up also starts
   * from boot, so the two intervals run in parallel. */
  if (!g.door_open) {
    g.door_wait = 1U;
    g.door_closed_ms = HAL_GetTick();
  }
  g.door_event = 0U;
  pir_prev = g.pir_level;
}

void presence_end(void)
{
  clear_rear_evidence();
}

void presence_begin(uint32_t now_ms)
{
  (void)now_ms;
  presence_end();
  /* Baseline the physical level so a PIR that is already HIGH cannot earn a
   * point without first going LOW and producing a fresh rising edge. */
  g.pir_level = (HAL_GPIO_ReadPin(PIN_PIR_Port, PIN_PIR_Pin) == GPIO_PIN_SET);
  pir_prev = g.pir_level;
}

void presence_task_100ms(uint32_t now_ms)
{
  uint8_t level;
  uint8_t rising;

  /* ---- Rear-door events and the 5 s post-close wait ------------------ */
  if (g.door_event) {
    g.door_event = 0U;
    if (g.door_open) {
      g.door_wait = 0U;
      g.door_closed_ms = 0U;
      clear_rear_evidence();
      pir_prev = g.pir_level;
      log_evt("DOOR open: rear IR/PIR evidence cleared");
    } else {
      g.door_wait = 1U;
      g.door_closed_ms = now_ms;
      clear_rear_evidence();
      pir_prev = g.pir_level;
      log_evt("DOOR closed: %lu ms rear wait started",
              (unsigned long)DOOR_CLOSE_WAIT_MS);
    }
  }

  if (g.door_open) {
    g.door_wait = 0U;
  } else if (g.door_wait &&
             (uint32_t)(now_ms - g.door_closed_ms) >= DOOR_CLOSE_WAIT_MS) {
    g.door_wait = 0U;
    log_evt("DOOR wait done: rear IR/PIR armed");
  }

  /* ---- PIR warm-up runs from MCU boot, in parallel with the door wait -- */
  if (!g.pir_ready && now_ms >= PIR_WARMUP_MS) {
    g.pir_ready = 1U;
    log_evt("PIR warm-up complete");
  }

  /* ---- PIR is sampled on every 100 ms tick, even outside monitoring and
   *      during the door wait, so only a fresh LOW -> HIGH edge can score. */
  level = g.pir_level;
  rising = (uint8_t)(level && !pir_prev);
  if (g.monitoring && !g.door_open && !g.door_wait &&
      g.pir_ready && rising) {
    g.pir_point = 1U;
    g.pir_last_ms = now_ms;
    log_evt("PIR rising edge scored");
  }
  pir_prev = level;

  if (!g.monitoring || g.door_open || g.door_wait) {
    /* No rear evidence may accumulate while the door is open or waiting. */
    clear_rear_evidence();
    return;
  }

  /* ---- Rear IR: continuous detection for IR_REAR_STABLE_MS ------------- */
  if (g.ir2) {
    if (!g.ir2_tracking) {
      g.ir2_tracking = 1U;
      g.ir2_since_ms = now_ms;
    } else if ((uint32_t)(now_ms - g.ir2_since_ms) >= IR_REAR_STABLE_MS) {
      g.ir_point = 1U;
    }
  } else {
    g.ir2_tracking = 0U;
    g.ir_point = 0U;
  }

  /* ---- PIR point expires if no newer edge arrives ---------------------- */
  if (g.pir_point && (uint32_t)(now_ms - g.pir_last_ms) >= PIR_HOLD_MS) {
    g.pir_point = 0U;
  }
}

void presence_tick_10ms(uint32_t now_ms)
{
  if (!g.monitoring) return;

  /* Fast clearing between 100 ms presence passes. */
  if (!g.ir2) {
    g.ir_point = 0U;
    g.ir2_tracking = 0U;
  }
  if (g.pir_point && (uint32_t)(now_ms - g.pir_last_ms) >= PIR_HOLD_MS) {
    g.pir_point = 0U;
  }
}
