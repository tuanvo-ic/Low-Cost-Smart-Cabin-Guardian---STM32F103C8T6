#ifndef __SEAT_THERMAL_H
#define __SEAT_THERMAL_H
#include "app.h"
void seat_thermal_init(void);
void seat_thermal_reset(void);
void seat_thermal_pair(uint32_t now_ms);
void seat_thermal_tick(uint32_t now_ms);
#endif
