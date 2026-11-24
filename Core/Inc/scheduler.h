/* scheduler.h — nhip 10ms / 100ms / 1s / 5s (Ho so muc 8.2) */
#ifndef __SCHEDULER_H
#define __SCHEDULER_H
#include <stdint.h>

void scheduler_init(void);
uint8_t scheduler_due_10ms(void);
uint8_t scheduler_due_100ms(void);
uint8_t scheduler_due_1s(void);
uint8_t scheduler_due_5s(void);

#endif
