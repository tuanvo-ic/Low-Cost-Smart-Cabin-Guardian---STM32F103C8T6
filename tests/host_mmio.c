#include "host_mmio.h"
RCC_TypeDef audit_rcc={.CSR=3U}; /* LSI ON/READY in this host fixture only */
IWDG_TypeDef audit_iwdg;
DWT_Type audit_dwt;
CoreDebug_Type audit_debug;
TIM_TypeDef audit_tim3;
