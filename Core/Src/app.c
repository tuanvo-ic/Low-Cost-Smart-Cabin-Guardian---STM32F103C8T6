#include "main.h"
#include "app.h"
#include "scheduler.h"
#include "inputs.h"
#include "presence.h"
#include "temperature.h"
#include "app_fsm.h"
#include "outputs.h"
#include "log_uart.h"
#include <stdio.h>
#include <math.h>

app_ctx_t g;

void fmt_1dec(char *buf, size_t n, float v)
{
  const char *sign;
  float a;
  unsigned w, f;
  if (!buf || !n) return;
  if (!isfinite(v) || v < -99.9f || v > 999.9f) {
    snprintf(buf, n, "--.-");
    return;
  }
  sign = (v < 0.0f) ? "-" : "";
  a = (v < 0.0f) ? -v : v;
  w = (unsigned)a;
  f = (unsigned)((a - (float)w) * 10.0f + 0.5f);
  if (f >= 10U) { w++; f = 0U; }
  snprintf(buf, n, "%s%u.%u", sign, w, f);
}

void fmt_temp_display(char *buf, size_t n, float v, uint8_t valid, uint8_t saturated)
{
  if (!buf || !n) return;
  if (!valid) snprintf(buf, n, "--.-");
  else if (saturated) snprintf(buf, n, ">50.0");
  else fmt_1dec(buf, n, v);
}

void app_iwdg_start(void)
{
  uint32_t guard = 0U;
  RCC->CSR |= 1U;
  while (!(RCC->CSR & 2U) && guard++ < 1000000U) { }
  IWDG->KR = 0x5555U;
  IWDG->PR = 4U;
  IWDG->RLR = IWDG_RELOAD;
  guard = 0U;
  while ((IWDG->SR & (IWDG_SR_PVU | IWDG_SR_RVU)) && guard++ < 1000000U) { }
  IWDG->KR = 0xCCCCU;
}

void app_iwdg_refresh(void) { IWDG->KR = 0xAAAAU; }

static void log_reset_cause(uint32_t csr)
{
  char why[40];
  size_t n = 0U;

  why[0] = '\0';
  if (csr & RCC_CSR_IWDGRSTF)
    n += (size_t)snprintf(why + n, sizeof(why) - n, "%sIWDG", n ? "|" : "");
  if (csr & RCC_CSR_PORRSTF)
    n += (size_t)snprintf(why + n, sizeof(why) - n, "%sPOR", n ? "|" : "");
  if (csr & RCC_CSR_PINRSTF)
    n += (size_t)snprintf(why + n, sizeof(why) - n, "%sPIN", n ? "|" : "");
  if (csr & RCC_CSR_SFTRSTF)
    n += (size_t)snprintf(why + n, sizeof(why) - n, "%sSFT", n ? "|" : "");
  if (!n) snprintf(why, sizeof(why), "NONE");
  log_evt("BOOT reset cause: %s (CSR=0x%08lX)", why,
          (unsigned long)csr);
}

void app_init(void)
{
  uint32_t reset_csr = RCC->CSR;

  log_init();
  log_reset_cause(reset_csr);
  RCC->CSR |= RCC_CSR_RMVF;   /* clear reset flags after logging */
  scheduler_init();
  inputs_init();
  presence_init();
  temperature_init();
  app_fsm_init();
  outputs_init();
  outputs_set_front_door(1U);
  log_evt("BOOT: engine=OFF latch=UNLOCKED buzzer=OFF");
  log_evt("PA2=LOCK/UNLOCK PA4=ENGINE PA5=CONFIRM REAR SEAT PA6=SERVO PB9=REAR DOOR PB1=PIR");
#ifdef DEBUG
  __HAL_DBGMCU_FREEZE_IWDG();
#endif
  app_iwdg_start();
}

void app_run(void)
{
  uint32_t now = HAL_GetTick();
  uint8_t due10;
  uint8_t due1s;

  if (scheduler_due_100ms()) {
    inputs_task_100ms(now);
    presence_task_100ms(now);
  }

  due10 = scheduler_due_10ms();
  if (due10) {
    inputs_task_10ms(now);
  }

  /* Sample/update sensors before the alarm state is evaluated and before the
   * central output manager decides LED, buzzer and LCD priority. */
  temperature_task(now);

  if (due10) {
    app_fsm_task_10ms(now);
    outputs_task_10ms(now);
  }

  due1s = scheduler_due_1s();
  if (due1s) {
    outputs_task_1s(now);
    log_status(now);
  }
  app_iwdg_refresh();
}
