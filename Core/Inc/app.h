#ifndef __APP_H
#define __APP_H
#include <stddef.h>
#include "app_config.h"

enum { LCD_BANNER_NONE = 0, LCD_BANNER_HOLDOFF_END, LCD_BANNER_MONITOR_START };

typedef enum {
  ST_NORMAL = 0,
  ST_MONITORING,
  ST_WAIT_DOOR,
  ST_HEAT_L1,
  ST_HEAT_L2,
  ST_CABIN_HOT
} app_state_t;

typedef struct {
  /* Commands and vehicle state */
  uint8_t engine_on, car_locked;
  /* Trip-cycle gate: ENGINE ON -> trip -> ENGINE OFF -> LOCK. Monitoring and
   * every heat alarm are impossible until the whole sequence has happened. */
  uint8_t trip_done;          /* ENGINE ON then OFF completed (cleared by next ENGINE ON) */
  uint8_t seq_armed;          /* LOCK pressed after that ENGINE OFF */

  /* Trip-end rear-seat reminder (does not use PIR or DS18B20). */
  uint8_t trip_door_opened;   /* rear door seen open while ENGINE is OFF (cycle half-done) */
  uint8_t trip_door_seen;     /* rear door completed an open -> closed cycle while ENGINE is OFF */
  uint8_t trip_ir2_seen;      /* IR2 detected something after the 5 s post-close wait, up to ENGINE OFF */
  uint8_t reminder_active;    /* reminder shown until PA5 confirms or ENGINE ON */
  uint32_t reminder_start_ms;
  uint8_t holdoff_active;     /* 10 s after PA5 confirmation: monitoring/alerts postponed */
  uint32_t holdoff_start_ms;
  uint8_t btn_engine_event, btn_lock_event, btn_confirm_event;

  /* One-shot LCD status banner (display only, never read by the logic). */
  uint8_t lcd_banner;         /* LCD_BANNER_* */

  /* Bluetooth repeat timers for L2 (object, both evidence) and L3 (cabin heat). */
  uint8_t bt_l2_active, bt_l3_active;
  uint32_t bt_l2_ms, bt_l3_ms;
  uint32_t lcd_banner_ms;

  /* Debounced sensor levels */
  uint8_t ir1, ir2, pir_level, pir_ready;
  uint8_t driver_present;     /* IR1 has stayed occupied for DRIVER_RETURN_STABLE_MS */
  uint8_t door_open;          /* debounced: 1 = rear door open */
  uint8_t door_event;         /* 1 = door state changed since last consume */
  uint8_t door_wait;          /* 1 = 5 s post-close wait still running */

  /* Presence evidence */
  uint8_t monitoring, ir_point, pir_point, temp_point;
  uint8_t ir2_tracking, empty_tracking;
  uint32_t ir2_since_ms, empty_since_ms, pir_last_ms, monitor_start_ms;
  uint32_t door_closed_ms;

  /* Object-with-heat alarm branch: 0 = none, 1 = IR2+(PIR|TEMP),
   * 2 = IR2+PIR+TEMP.  It never downgrades inside one monitoring cycle. */
  uint8_t heat_alarm_level;
  uint8_t heat_alarm_points;  /* evidence mask at last level change */
  uint32_t heat_alarm_ms;     /* level-1/level-2 start for buzzer pattern */

  /* Cabin-overheat alarm branch, independent of the object branch. */
  uint8_t cabin_hot_alarm;
  uint8_t cabin_hot_count;
  uint32_t cabin_hot_ms;      /* activation time for the red-LED blink */

  uint32_t uptime_ms;

  /* Outputs */
  uint16_t servo_deg;

  /* Temperature */
  float temp_c, humidity, seat_temp_c, seat_delta_t;
  uint8_t temp_valid, seat_valid, temp_saturated, seat_delta_cnt;
  uint32_t temp_pair_seq, temp_pair_start_ms, temp_pair_ms;

  uint8_t state;
} app_ctx_t;

extern app_ctx_t g;

void app_init(void);
void app_run(void);
void app_iwdg_start(void);
void app_iwdg_refresh(void);
void fmt_1dec(char *buf, size_t n, float v);
void fmt_temp_display(char *buf, size_t n, float v, uint8_t valid, uint8_t saturated);

#endif
