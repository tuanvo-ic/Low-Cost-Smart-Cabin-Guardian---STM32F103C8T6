#include "main.h"

void HAL_MspInit(void)
{
  __HAL_RCC_AFIO_CLK_ENABLE();
  __HAL_RCC_PWR_CLK_ENABLE();
  /* Keep SWD on PA13/PA14; release PB4 from JTAG. */
  __HAL_AFIO_REMAP_SWJ_NOJTAG();
}

void HAL_I2C_MspInit(I2C_HandleTypeDef *hi2c)
{
  GPIO_InitTypeDef p = {0};
  if (hi2c->Instance != I2C1) return;
  __HAL_RCC_GPIOB_CLK_ENABLE();
  p.Pin = GPIO_PIN_6 | GPIO_PIN_7;
  p.Mode = GPIO_MODE_AF_OD;
  p.Speed = GPIO_SPEED_FREQ_HIGH;
  HAL_GPIO_Init(GPIOB, &p);
  __HAL_RCC_I2C1_CLK_ENABLE();
}

void HAL_I2C_MspDeInit(I2C_HandleTypeDef *hi2c)
{
  if (hi2c->Instance != I2C1) return;
  __HAL_RCC_I2C1_CLK_DISABLE();
  HAL_GPIO_DeInit(GPIOB, GPIO_PIN_6 | GPIO_PIN_7);
}

void HAL_UART_MspInit(UART_HandleTypeDef *huart)
{
  GPIO_InitTypeDef p = {0};
  if (huart->Instance == USART3) {
    __HAL_RCC_USART3_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    p.Pin = PIN_BT_TX_Pin;
    p.Mode = GPIO_MODE_AF_PP;
    p.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(PIN_BT_TX_Port, &p);
    p.Pin = PIN_BT_RX_Pin;
    p.Mode = GPIO_MODE_INPUT;
    p.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(PIN_BT_RX_Port, &p);
    return;
  }
  if (huart->Instance != USART1) return;
  __HAL_RCC_USART1_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  p.Pin = GPIO_PIN_9;
  p.Mode = GPIO_MODE_AF_PP;
  p.Speed = GPIO_SPEED_FREQ_HIGH;
  HAL_GPIO_Init(GPIOA, &p);
  p.Pin = GPIO_PIN_10;
  p.Mode = GPIO_MODE_INPUT;
  p.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOA, &p);
}

void HAL_UART_MspDeInit(UART_HandleTypeDef *huart)
{
  if (huart->Instance == USART3) {
    __HAL_RCC_USART3_CLK_DISABLE();
    HAL_GPIO_DeInit(PIN_BT_TX_Port, PIN_BT_TX_Pin | PIN_BT_RX_Pin);
    return;
  }
  if (huart->Instance != USART1) return;
  __HAL_RCC_USART1_CLK_DISABLE();
  HAL_GPIO_DeInit(GPIOA, GPIO_PIN_9 | GPIO_PIN_10);
}
