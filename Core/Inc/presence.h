#ifndef __PRESENCE_H
#define __PRESENCE_H
#include "app.h"
void presence_init(void);
void presence_begin(uint32_t now_ms);
void presence_end(void);
void presence_task_100ms(uint32_t now_ms);
void presence_tick_10ms(uint32_t now_ms);
#endif
