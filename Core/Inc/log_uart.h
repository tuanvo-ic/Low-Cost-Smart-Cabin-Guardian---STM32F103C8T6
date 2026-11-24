#ifndef __LOG_UART_H
#define __LOG_UART_H
#include "app.h"
void log_init(void);
void log_evt(const char *fmt, ...);
void log_status(uint32_t now_ms);
/* One text line to the phone through the HC-06 (USART3). Also logged on UART1. */
void bt_notify(const char *fmt, ...);
#endif
