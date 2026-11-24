#ifndef __APP_FSM_H
#define __APP_FSM_H
#include "app.h"
void app_fsm_init(void);
void app_fsm_task_10ms(uint32_t now_ms);
const char *app_fsm_state_name(uint8_t state);
uint8_t app_fsm_points(void);
#endif
