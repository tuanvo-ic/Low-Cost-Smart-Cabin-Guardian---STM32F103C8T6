#ifndef __OUTPUTS_H
#define __OUTPUTS_H
#include "app.h"
void outputs_init(void);
void outputs_task_10ms(uint32_t now_ms);
void outputs_task_1s(uint32_t now_ms);
void outputs_update_alarm(uint32_t now_ms);
void outputs_set_front_door(uint8_t open);
void outputs_servo_deg(uint16_t deg);
#if defined(HOST_TEST) && LCD_ENABLED
void outputs_debug_lcd_lines(char *line1, char *line2);
#endif
#endif
