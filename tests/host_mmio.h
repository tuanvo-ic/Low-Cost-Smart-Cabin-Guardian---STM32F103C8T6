#ifndef AUDIT_HOST_MMIO_H
#define AUDIT_HOST_MMIO_H
/* Host-only register storage. Application code and algorithms remain unchanged.
 * This allows app_init/temperature_init/IWDG register writes on Linux.
 * It does not emulate oscillator, watchdog, interrupt or bus timing behavior.
 */
#include "main.h"
extern RCC_TypeDef audit_rcc;
extern IWDG_TypeDef audit_iwdg;
extern DWT_Type audit_dwt;
extern CoreDebug_Type audit_debug;
extern TIM_TypeDef audit_tim3;
#undef RCC
#undef IWDG
#undef DWT
#undef CoreDebug
#undef TIM3
#define RCC (&audit_rcc)
#define IWDG (&audit_iwdg)
#define DWT (&audit_dwt)
#define CoreDebug (&audit_debug)
#define TIM3 (&audit_tim3)
#endif
