#include "log_uart.h"
#include "app_fsm.h"
#include "main.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

static void log_write(const char *s)
{
  (void)HAL_UART_Transmit(&huart1, (const uint8_t *)s, (uint16_t)strlen(s), 50U);
}

void log_init(void)
{
  log_write("\r\n# cabin monitor: object-with-heat + cabin overheat / USART1 115200 8N1\r\n");
  log_write("# t,ENG,LOCK,SEQ,DOOR,WAIT,MON,IR1,IR2,PIR,PTS,HEAT,APTS,HOT,HOTN,ST,T,SEAT\r\n");
}

void log_evt(const char *fmt, ...)
{
  char msg[128], line[160];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(msg, sizeof(msg), fmt, ap);
  va_end(ap);
  snprintf(line, sizeof(line), "[EVT] t=%lu %s\r\n",
           (unsigned long)HAL_GetTick(), msg);
  log_write(line);
}

void bt_notify(const char *fmt, ...)
{
  char msg[72], line[80];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(msg, sizeof(msg), fmt, ap);
  va_end(ap);
  snprintf(line, sizeof(line), "%s\r\n", msg);
  (void)HAL_UART_Transmit(&huart3, (const uint8_t *)line, (uint16_t)strlen(line), 100U);
  log_evt("BT sent: %s", msg);
}

void log_status(uint32_t now_ms)
{
  char cabin[10], seat[10], line[180];
  fmt_temp_display(cabin, sizeof(cabin), g.temp_c, g.temp_valid, g.temp_saturated);
  fmt_temp_display(seat, sizeof(seat), g.seat_temp_c, g.seat_valid, 0U);
  snprintf(line, sizeof(line),
           "%lu,ENG=%u,LOCK=%u,SEQ=%u,DOOR=%u,WAIT=%u,MON=%u,"
           "IR1=%u,IR2=%u,PIR=%u,PTS=%u,HEAT=%u,APTS=%u,"
           "HOT=%u,HOTN=%u,ST=%s,T=%sC,SEAT=%sC\r\n",
           (unsigned long)now_ms, g.engine_on, g.car_locked, g.seq_armed, g.door_open,
           g.door_wait, g.monitoring, g.ir1, g.ir2, g.pir_level,
           app_fsm_points(), g.heat_alarm_level, g.heat_alarm_points,
           g.cabin_hot_alarm, g.cabin_hot_count,
           app_fsm_state_name(g.state), cabin, seat);
  log_write(line);
}
