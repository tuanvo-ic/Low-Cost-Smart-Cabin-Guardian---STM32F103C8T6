/* scheduler.c — cac task khong chan, dua tren HAL_GetTick() */
#include "scheduler.h"
#include "main.h"

static uint32_t t10, t100, t1s, t5s;

void scheduler_init(void) {
  uint32_t n = HAL_GetTick();
  t10 = n; t100 = n; t1s = n; t5s = n;
}

uint8_t scheduler_due_10ms(void) {
  uint32_t n = HAL_GetTick();
  if ((n - t10) >= 10U) { t10 += 10U; if (n - t10 > 100U) t10 = n; return 1; }
  return 0;
}
uint8_t scheduler_due_100ms(void) {
  uint32_t n = HAL_GetTick();
  if ((n - t100) >= 100U) { t100 += 100U; if (n - t100 > 500U) t100 = n; return 1; }
  return 0;
}
uint8_t scheduler_due_1s(void) {
  uint32_t n = HAL_GetTick();
  if ((n - t1s) >= 1000U) { t1s += 1000U; if (n - t1s > 2000U) t1s = n; return 1; }
  return 0;
}
uint8_t scheduler_due_5s(void) {
  uint32_t n = HAL_GetTick();
  if ((n - t5s) >= 5000U) { t5s += 5000U; if (n - t5s > 10000U) t5s = n; return 1; }
  return 0;
}
