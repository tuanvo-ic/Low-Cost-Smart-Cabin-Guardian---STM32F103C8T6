#include <stdio.h>
#include "app_config.h"

typedef struct { GPIO_TypeDef *port; uint16_t pin; GPIO_TypeDef *want_port; uint16_t want_pin; } pin_t;
#define PIN_ENTRY(name, port, number) {PIN_##name##_Port, PIN_##name##_Pin, port, GPIO_PIN_##number}
static const pin_t pins[] = {
  PIN_ENTRY(DS18B20, GPIOA, 0), PIN_ENTRY(ENGINE, GPIOA, 4),
  PIN_ENTRY(LOCK, GPIOA, 2), PIN_ENTRY(CONFIRM, GPIOA, 5),
  PIN_ENTRY(TEMP, GPIOA, 7), PIN_ENTRY(SERVO, GPIOA, 6),
  PIN_ENTRY(LOG_TX, GPIOA, 9), PIN_ENTRY(LOG_RX, GPIOA, 10),
  PIN_ENTRY(BT_TX, GPIOB, 10), PIN_ENTRY(BT_RX, GPIOB, 11),
  PIN_ENTRY(IR1, GPIOB, 0), PIN_ENTRY(PIR, GPIOB, 1),
  PIN_ENTRY(IR2, GPIOB, 4), PIN_ENTRY(LCD_SCL, GPIOB, 6),
  PIN_ENTRY(LCD_SDA, GPIOB, 7), PIN_ENTRY(DOOR, GPIOB, 9),
  PIN_ENTRY(LED_GREEN, GPIOB, 12), PIN_ENTRY(LED_YELLOW, GPIOB, 13),
  PIN_ENTRY(LED_RED, GPIOB, 14), PIN_ENTRY(BUZZER, GPIOB, 15),
  PIN_ENTRY(HEARTBEAT, GPIOC, 13)
};

int main(void)
{
  unsigned fail = 0U;
  size_t n = sizeof(pins) / sizeof(pins[0]);
  for (size_t i = 0; i < n; i++) {
    if (pins[i].port != pins[i].want_port || pins[i].pin != pins[i].want_pin) fail++;
    for (size_t j = 0; j < i; j++)
      if (pins[i].port == pins[j].port && pins[i].pin == pins[j].pin) fail++;
  }
  printf("PINMAP: %zu pins, %u failures\n", n, fail);
  return fail ? 1 : 0;
}
