#ifndef __TEMPERATURE_H
#define __TEMPERATURE_H
#include "app.h"
void temperature_init(void);
void temperature_task(uint32_t now_ms);
/* New valid DHT11 sample: update the independent cabin-overheat branch. */
void temperature_hot_on_sample(void);
/* Suspend the hot branch and discard its consecutive-sample history. DHT11
 * sampling itself continues; fresh samples are required after re-enabling. */
void temperature_hot_reset(void);
#endif
