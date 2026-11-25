#include "temperature.h"
#include "dht11.h"
#include "ds18b20.h"
#include "seat_thermal.h"
#include "log_uart.h"
#include "main.h"
#include <math.h>

static uint8_t converting;
static uint32_t convert_start_ms, next_start_ms;

void temperature_init(void)
{
  g.temp_valid = g.seat_valid = 0U;
  g.temp_pair_seq = 0U;
  g.temp_pair_start_ms = g.temp_pair_ms = 0U;
  g.cabin_hot_alarm = 0U;
  g.cabin_hot_count = 0U;
  g.cabin_hot_ms = 0U;
  converting = 0U;
  next_start_ms = HAL_GetTick();
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  DWT->CYCCNT = 0U;
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
  ds18b20_init();
  seat_thermal_init();
}

void temperature_hot_reset(void)
{
  g.cabin_hot_alarm = 0U;
  g.cabin_hot_count = 0U;
  g.cabin_hot_ms = 0U;
}

/* Cabin-overheat branch (L3). Only fresh, valid DHT11 samples are used and it
 * needs rear-seat IR2 evidence (g.ir_point: IR2 held for IR_REAR_STABLE_MS with
 * the door closed and armed). Three consecutive samples >= 45 C WITH IR2 latch
 * the alarm; a sample without IR2 or below 45 C restarts the count. Once
 * latched it stays until the cabin drops to <= 42 C or monitoring ends, so a
 * flickering IR2 cannot silence it. */
void temperature_hot_on_sample(void)
{
  char t[10];

  if (!g.monitoring || g.driver_present) {
    temperature_hot_reset();
    return;
  }
  if (!g.temp_valid) {
    if (!g.cabin_hot_alarm) g.cabin_hot_count = 0U;
    return;
  }

  if (g.cabin_hot_alarm) {
    if (g.temp_c <= CABIN_HOT_CLEAR_C) {
      g.cabin_hot_alarm = 0U;
      g.cabin_hot_count = 0U;
      g.cabin_hot_ms = 0U;
      fmt_1dec(t, sizeof(t), g.temp_c);
      log_evt("CABIN HOT clear: cabin=%sC <= %.0fC", t, CABIN_HOT_CLEAR_C);
    }
    return;
  }

  if (g.ir_point && g.temp_c >= CABIN_HOT_TRIGGER_C) {
    if (g.cabin_hot_count < CABIN_HOT_SAMPLES) g.cabin_hot_count++;
    if (g.cabin_hot_count >= CABIN_HOT_SAMPLES) {
      g.cabin_hot_alarm = 1U;
      g.cabin_hot_ms = HAL_GetTick();
      fmt_1dec(t, sizeof(t), g.temp_c);
      log_evt("ALERT CABIN HOT: cabin=%sC, %u samples >= %.0fC",
              t, (unsigned)CABIN_HOT_SAMPLES, CABIN_HOT_TRIGGER_C);
    }
  } else {
    g.cabin_hot_count = 0U;
  }
}

static void publish_pair(uint32_t now_ms, uint8_t ds_ok, float seat)
{
  float cabin = 0.0f, humidity = 0.0f;
  uint8_t dht_ok = dht11_read(&cabin, &humidity);
  g.seat_valid = (ds_ok && isfinite(seat) && seat >= -55.0f &&
                  seat <= 125.0f && seat != 85.0f) ? 1U : 0U;
  if (g.seat_valid) g.seat_temp_c = seat;
  g.temp_valid = (dht_ok && isfinite(cabin) && isfinite(humidity) &&
                  cabin >= 0.0f && cabin <= 50.0f &&
                  humidity >= 0.0f && humidity <= 100.0f) ? 1U : 0U;
  if (g.temp_valid) {
    g.temp_c = cabin;
    g.humidity = humidity;
    g.temp_saturated = dht11_saturated;
  } else g.temp_saturated = 0U;
  temperature_hot_on_sample();
  g.temp_pair_ms = now_ms;
  g.temp_pair_seq++;
  seat_thermal_pair(now_ms);
  {
    char c[10], s[10];
    fmt_temp_display(c, sizeof(c), g.temp_c, g.temp_valid, g.temp_saturated);
    fmt_temp_display(s, sizeof(s), g.seat_temp_c, g.seat_valid, 0U);
    log_evt("PAIR cabin=%sC seat=%sC delta_ok=%u count=%u DHTerr=%u DSerr=%u",
            c, s, g.temp_point, g.seat_delta_cnt, dht11_error, ds18b20_error);
  }
}

void temperature_task(uint32_t now_ms)
{
  if (converting) {
    uint32_t elapsed = (uint32_t)(now_ms - convert_start_ms);
    uint8_t done;

    /* Do not poll the bus during the minimum conversion time. */
    if (elapsed < DS18B20_CONVERT_MS) return;

    done = ds18b20_conversion_done();
    if (done || elapsed >= DS18B20_TIMEOUT_MS) {
      float seat = 0.0f;
      uint8_t ok = ds18b20_read_result(&seat);
      if (!done) {
        /* A missing done bit after 1 s is a conversion timeout even if the
         * scratchpad happens to read back successfully. Keep a more specific
         * cause (1 no presence, 2 bad CRC, 4 bus low, 5 reads 85 C) when the
         * read already reported one, so the log shows why. */
        if (ds18b20_error == 0U) ds18b20_error = 3U;
        ok = 0U;
      }
      converting = 0U;
      publish_pair(now_ms, ok, seat);
    }
    return;
  }
  if ((int32_t)(now_ms - next_start_ms) < 0) return;
  convert_start_ms = now_ms;
  g.temp_pair_start_ms = now_ms;
  next_start_ms = now_ms + TEMP_SAMPLE_PERIOD_MS;
  if (ds18b20_start_conversion()) converting = 1U;
  else publish_pair(now_ms, 0U, 0.0f);
}
