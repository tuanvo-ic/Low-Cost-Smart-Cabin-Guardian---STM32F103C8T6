#include "seat_thermal.h"
#include <math.h>

static uint32_t last_pair_seq;

void seat_thermal_init(void)
{
  last_pair_seq = 0U;
  seat_thermal_reset();
}

void seat_thermal_reset(void)
{
  g.temp_point = 0U;
  g.seat_delta_cnt = 0U;
  g.seat_delta_t = 0.0f;
  last_pair_seq = g.temp_pair_seq;
}

void seat_thermal_pair(uint32_t now_ms)
{
  if (g.temp_pair_seq == last_pair_seq) return;
  last_pair_seq = g.temp_pair_seq;
  if (!g.monitoring ||
      (int32_t)(g.temp_pair_start_ms - g.monitor_start_ms) < 0 ||
      (uint32_t)(now_ms - g.temp_pair_start_ms) > TEMP_PAIR_MAX_AGE_MS ||
      !g.seat_valid || !g.temp_valid ||
      !isfinite(g.seat_temp_c) || !isfinite(g.temp_c)) {
    g.temp_point = 0U;
    g.seat_delta_cnt = 0U;
    return;
  }
  g.seat_delta_t = g.seat_temp_c - g.temp_c;
  if (g.seat_delta_t >= SEAT_DELTA_C) {
    if (g.seat_delta_cnt < SEAT_DELTA_SUSTAIN_N) g.seat_delta_cnt++;
    if (g.seat_delta_cnt >= SEAT_DELTA_SUSTAIN_N) g.temp_point = 1U;
  } else {
    g.seat_delta_cnt = 0U;
    g.temp_point = 0U;
  }
}

void seat_thermal_tick(uint32_t now_ms)
{
  if (g.seat_delta_cnt &&
      (uint32_t)(now_ms - g.temp_pair_ms) > TEMP_PAIR_MAX_AGE_MS) {
    g.temp_point = 0U;
    g.seat_delta_cnt = 0U;
  }
}
