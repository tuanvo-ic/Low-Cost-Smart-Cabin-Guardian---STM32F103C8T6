#include "app_fsm.h"
#include "presence.h"
#include "seat_thermal.h"
#include "temperature.h"
#include "outputs.h"
#include "log_uart.h"

/* Phone notifications over HC-06. L1 is sent where it is raised (once per
 * episode). L2 and L3 are sent when they start and then repeat while active,
 * L3 faster than L2. Display/phone only: nothing here changes any alarm state. */
static void bt_alarm_task(uint32_t now_ms)
{
  if (g.heat_alarm_level >= 2U) {
    if (!g.bt_l2_active || (uint32_t)(now_ms - g.bt_l2_ms) >= BT_L2_REPEAT_MS) {
      g.bt_l2_active = 1U;
      g.bt_l2_ms = now_ms;
      bt_notify("CANH BAO L2: vat nong o ghe sau (IR2+PIR+TEMP)");
    }
  } else {
    g.bt_l2_active = 0U;
  }

  if (g.cabin_hot_alarm) {
    if (!g.bt_l3_active || (uint32_t)(now_ms - g.bt_l3_ms) >= BT_L3_REPEAT_MS) {
      char t[10];
      g.bt_l3_active = 1U;
      g.bt_l3_ms = now_ms;
      fmt_1dec(t, sizeof(t), g.temp_c);
      bt_notify("CANH BAO L3: nhiet do khoang cao %sC", t);
    }
  } else {
    g.bt_l3_active = 0U;
  }
}

static void alarm_reset(void)
{
  g.heat_alarm_level = 0U;
  g.heat_alarm_points = 0U;
  g.heat_alarm_ms = 0U;
  temperature_hot_reset();
}

static void monitor_stop(void)
{
  g.lcd_banner = LCD_BANNER_NONE;
  if (g.monitoring) log_evt("MONITOR stop");
  g.monitoring = 0U;
  presence_end();
  seat_thermal_reset();
  alarm_reset();
}

static void monitor_start(uint32_t now_ms)
{
  g.monitoring = 1U;
  g.monitor_start_ms = now_ms;
  presence_begin(now_ms);
  seat_thermal_reset();
  alarm_reset();          /* fresh cycle: no old alert or old DHT history */
  g.lcd_banner = LCD_BANNER_MONITOR_START;
  g.lcd_banner_ms = now_ms;
  log_evt("MONITOR start: engine=OFF lock=LOCKED driver=EMPTY");
}

void app_fsm_init(void)
{
  g.engine_on = 0U;
  g.car_locked = 0U;
  g.trip_done = 0U;
  g.seq_armed = 0U;
  g.trip_door_opened = g.trip_door_seen = g.trip_ir2_seen = 0U;
  g.reminder_active = 0U;
  g.holdoff_active = 0U;
  g.lcd_banner = LCD_BANNER_NONE;
  g.monitoring = 0U;
  g.empty_tracking = 0U;
  g.heat_alarm_level = 0U;
  g.heat_alarm_points = 0U;
  g.heat_alarm_ms = 0U;
  g.state = ST_NORMAL;
  temperature_hot_reset();
}

const char *app_fsm_state_name(uint8_t state)
{
  switch (state) {
    case ST_NORMAL: return "NORMAL";
    case ST_MONITORING: return "MONITORING";
    case ST_WAIT_DOOR: return "WAIT_DOOR";
    case ST_HEAT_L1: return "HEAT_L1";
    case ST_HEAT_L2: return "HEAT_L2";
    case ST_CABIN_HOT: return "CABIN_HOT";
    default: return "UNKNOWN";
  }
}

uint8_t app_fsm_points(void)
{
  return (uint8_t)((g.ir_point ? 1U : 0U) |
                   (g.pir_point ? 2U : 0U) |
                   (g.temp_point ? 4U : 0U));
}

void app_fsm_task_10ms(uint32_t now_ms)
{
  uint8_t points;

  g.uptime_ms = now_ms;

  /* ---- Reminder evidence --------------------------------------------------
   * (1) Door: while ENGINE is OFF the rear door must complete an open -> closed
   *     cycle. Re-opening it restarts the cycle and clears the IR2 evidence.
   * (2) IR2: counted only once that cycle is done and the door has stayed closed
   *     for DOOR_CLOSE_WAIT_MS (g.door_wait == 0). It is then watched through the
   *     rest of the OFF period and the whole ENGINE ON trip, until ENGINE OFF. */
  if (!g.engine_on) {
    if (g.door_open) {
      g.trip_door_opened = 1U;
      g.trip_door_seen = 0U;
      g.trip_ir2_seen = 0U;
    } else if (g.trip_door_opened) {
      g.trip_door_seen = 1U;              /* opened, then closed */
    }
  }
  if (g.trip_door_seen && !g.door_open && !g.door_wait && g.ir2) g.trip_ir2_seen = 1U;

  /* ---- PA4: ENGINE ON/OFF --------------------------------------------- */
  if (g.btn_engine_event) {
    g.btn_engine_event = 0U;
    g.engine_on = !g.engine_on;
    g.seq_armed = 0U;                   /* any engine change cancels arming */
    if (g.engine_on) {
      g.trip_done = 0U;                 /* a new trip cycle starts */
      g.trip_door_opened = 0U;          /* door cycle done in OFF is kept; a half cycle is not */
      g.lcd_banner = LCD_BANNER_NONE;
      g.reminder_active = 0U;           /* previous reminder / hold-off is void */
      g.holdoff_active = 0U;
      if (g.car_locked) {               /* a car in a trip cycle is never locked */
        g.car_locked = 0U;
#if LOCK_DRIVES_SERVO
        outputs_set_front_door(1U);
#endif
        log_evt("ENGINE ON: car auto-UNLOCKED");
      }
      log_evt("ENGINE ON: trip cycle started, monitoring blocked");
    } else {
      g.trip_done = 1U;                 /* ON -> OFF completed */
      if (g.trip_door_seen && g.trip_ir2_seen) {
        g.reminder_active = 1U;
        g.reminder_start_ms = now_ms;
        log_evt("REMINDER: rear door open/close cycle + IR2 seen before ENGINE OFF, check rear seat (PA5 to confirm)");
      }
      g.trip_door_opened = g.trip_door_seen = g.trip_ir2_seen = 0U;   /* new OFF period */
      log_evt("ENGINE OFF: trip cycle complete, press LOCK to arm monitoring");
    }
  }

  /* ---- PA5: rear-seat CONFIRM only. Never touches car_locked/seq_armed or
   *      the servo. Accepted only while a trip-end reminder is pending. ------ */
  if (g.btn_confirm_event) {
    g.btn_confirm_event = 0U;
    if (g.reminder_active) {
      g.reminder_active = 0U;
      g.holdoff_active = 1U;
      g.holdoff_start_ms = now_ms;
      log_evt("REAR SEAT CHECK confirmed by PA5: monitoring/alerts held off %lu ms",
              (unsigned long)CHECK_HOLDOFF_MS);
    } else {
      log_evt("PA5 ignored: no rear-seat reminder pending");
    }
  }

  /* ---- PA2: single toggle LOCK <-> UNLOCK ------------------------------- */
  if (g.btn_lock_event) {
    g.btn_lock_event = 0U;
    if (!g.car_locked && g.engine_on) {
      log_evt("LOCK ignored: engine is ON");
    } else if (!g.car_locked) {
      g.car_locked = 1U;
      g.empty_tracking = 0U;
      g.seq_armed = g.trip_done;        /* ON -> OFF -> LOCK in this order */
#if LOCK_DRIVES_SERVO
      outputs_set_front_door(0U);       /* latch engaged */
#endif
      log_evt(g.seq_armed ? "LOCK engaged by PA2: monitoring armed"
                          : "LOCK engaged by PA2: NOT armed (need ENGINE ON->OFF first)");
    } else {
      g.car_locked = 0U;
      g.seq_armed = 0U;
      g.holdoff_active = 0U;
#if LOCK_DRIVES_SERVO
      outputs_set_front_door(1U);       /* latch released */
#endif
      if (g.heat_alarm_level || g.cabin_hot_alarm)
        log_evt("UNLOCK: heat/cabin alarms cleared");
      monitor_stop();
      g.empty_tracking = 0U;
      log_evt("UNLOCK released by PA2");
    }
  }

  /* ---- 10 s hold-off after the PA5 confirmation (HAL_GetTick based) ----- */
  if (g.holdoff_active &&
      (uint32_t)(now_ms - g.holdoff_start_ms) >= CHECK_HOLDOFF_MS) {
    g.holdoff_active = 0U;
    g.lcd_banner = LCD_BANNER_HOLDOFF_END;
    g.lcd_banner_ms = now_ms;
    log_evt("HOLD-OFF ended: monitoring and alerts re-enabled");
  }

  /* ---- MONITORING entry: full sequence ENGINE ON -> OFF -> LOCK, then
   *      ENGINE OFF, LOCKED and driver seat empty for 2 s ------------------ */
  if (g.monitoring) {
    /* A real driver return is debounced for DRIVER_RETURN_STABLE_MS in
     * inputs.c. Short IR1 noise must not stop monitoring or clear alarms. */
    if (g.engine_on || !g.car_locked || !g.seq_armed || g.holdoff_active ||
        g.driver_present) {
      g.empty_tracking = 0U;
      monitor_stop();
    }
  } else if (!g.engine_on && g.car_locked && g.seq_armed && !g.holdoff_active &&
             !g.ir1) {
    if (!g.empty_tracking) {
      g.empty_tracking = 1U;
      g.empty_since_ms = now_ms;
    } else if ((uint32_t)(now_ms - g.empty_since_ms) >= DRIVER_EMPTY_STABLE_MS) {
      monitor_start(now_ms);
    }
  } else {
    g.empty_tracking = 0U;
  }

  /* Presence owns the rear-door wait, IR2 3 s filter and PIR edge filter.
   * Temperature has already run before output aggregation in this cycle. */
  presence_tick_10ms(now_ms);
  seat_thermal_tick(now_ms);

  /* ---- Object-with-heat branch: IR2 && (PIR || TEMP) ------------------- */
  points = app_fsm_points();
  if (g.monitoring && g.seq_armed && !g.engine_on && g.car_locked &&
      !g.holdoff_active && !g.driver_present) {
    if (g.ir_point && g.pir_point && g.temp_point) {
      if (g.heat_alarm_level < 2U) {
        uint8_t old = g.heat_alarm_level;
        g.heat_alarm_level = 2U;
        g.heat_alarm_points = points;
        if (old == 0U) g.heat_alarm_ms = now_ms;
        log_evt(old ? "ALERT HEAT L2 upgrade: IR2+PIR+TEMP mask=%u"
                    : "ALERT HEAT L2: IR2+PIR+TEMP mask=%u", points);
      }
    } else if (g.ir_point && (g.pir_point || g.temp_point)) {
      if (g.heat_alarm_level < 1U) {
        g.heat_alarm_level = 1U;
        g.heat_alarm_points = points;
        g.heat_alarm_ms = now_ms;
        log_evt("ALERT HEAT L1: IR2 + %s mask=%u",
                g.pir_point ? "PIR" : "TEMP", points);
        /* L1 is phone-only: no LED, buzzer or LCD alarm (see outputs.c). */
        bt_notify("CANH BAO L1: co vat nong o ghe sau (IR2+%s)",
                  g.pir_point ? "PIR" : "TEMP");
      }
    }
  }

  bt_alarm_task(now_ms);

  /* Priority state: cabin heat, object L2, object L1, monitoring. */
  if (g.cabin_hot_alarm) {
    g.state = ST_CABIN_HOT;
  } else if (g.heat_alarm_level >= 2U) {
    g.state = ST_HEAT_L2;
  } else if (g.heat_alarm_level == 1U) {
    g.state = ST_HEAT_L1;
  } else if (g.monitoring && (g.door_open || g.door_wait)) {
    g.state = ST_WAIT_DOOR;
  } else if (g.monitoring) {
    g.state = ST_MONITORING;
  } else {
    g.state = ST_NORMAL;
  }
}
