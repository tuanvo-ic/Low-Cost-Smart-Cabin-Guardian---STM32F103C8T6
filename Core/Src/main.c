#include "main.h"

I2C_HandleTypeDef hi2c1;
UART_HandleTypeDef huart1;
UART_HandleTypeDef huart3;

static void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_I2C1_Init(void);
static void MX_USART1_UART_Init(void);
static void MX_USART3_UART_Init(void);

int main(void)
{
  HAL_Init();
  SystemClock_Config();
  MX_GPIO_Init();
  MX_I2C1_Init();
  MX_USART1_UART_Init();
  MX_USART3_UART_Init();
  app_init();
  while (1) app_run();
}

static void SystemClock_Config(void)
{
  RCC_OscInitTypeDef osc = {0};
  RCC_ClkInitTypeDef clk = {0};
  osc.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  osc.HSEState = RCC_HSE_ON;
  osc.HSEPredivValue = RCC_HSE_PREDIV_DIV1;
  osc.HSIState = RCC_HSI_ON;
  osc.PLL.PLLState = RCC_PLL_ON;
  osc.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  osc.PLL.PLLMUL = RCC_PLL_MUL9;
  if (HAL_RCC_OscConfig(&osc) != HAL_OK) Error_Handler();
  clk.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK |
                  RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
  clk.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  clk.AHBCLKDivider = RCC_SYSCLK_DIV1;
  clk.APB1CLKDivider = RCC_HCLK_DIV2;
  clk.APB2CLKDivider = RCC_HCLK_DIV1;
  if (HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_2) != HAL_OK) Error_Handler();
}

static void MX_I2C1_Init(void)
{
  hi2c1.Instance = I2C1;
  hi2c1.Init.ClockSpeed = 100000;
  hi2c1.Init.DutyCycle = I2C_DUTYCYCLE_2;
  hi2c1.Init.OwnAddress1 = 0;
  hi2c1.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
  hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
  hi2c1.Init.OwnAddress2 = 0;
  hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
  hi2c1.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
  if (HAL_I2C_Init(&hi2c1) != HAL_OK) Error_Handler();
}

static void MX_USART1_UART_Init(void)
{
  huart1.Instance = USART1;
  huart1.Init.BaudRate = LOG_BAUD;
  huart1.Init.WordLength = UART_WORDLENGTH_8B;
  huart1.Init.StopBits = UART_STOPBITS_1;
  huart1.Init.Parity = UART_PARITY_NONE;
  huart1.Init.Mode = UART_MODE_TX_RX;
  huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart1.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart1) != HAL_OK) Error_Handler();
}

static void MX_USART3_UART_Init(void)
{
  huart3.Instance = USART3;
  huart3.Init.BaudRate = BT_BAUD;
  huart3.Init.WordLength = UART_WORDLENGTH_8B;
  huart3.Init.StopBits = UART_STOPBITS_1;
  huart3.Init.Parity = UART_PARITY_NONE;
  huart3.Init.Mode = UART_MODE_TX_RX;
  huart3.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart3.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart3) != HAL_OK) Error_Handler();
}

static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef p = {0};
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_GPIOC_CLK_ENABLE();

  HAL_GPIO_WritePin(GPIOA, PIN_DS18B20_Pin | PIN_TEMP_Pin, GPIO_PIN_SET);
  p.Pin = PIN_DS18B20_Pin | PIN_TEMP_Pin;
  p.Mode = GPIO_MODE_OUTPUT_OD;
  p.Pull = GPIO_NOPULL;
  p.Speed = GPIO_SPEED_FREQ_HIGH;
  HAL_GPIO_Init(GPIOA, &p);

  p.Pin = PIN_ENGINE_Pin | PIN_LOCK_Pin | PIN_CONFIRM_Pin;
  p.Mode = GPIO_MODE_INPUT;
  p.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(GPIOA, &p);

  p.Pin = PIN_SERVO_Pin;
  p.Mode = GPIO_MODE_AF_PP;
  p.Pull = GPIO_NOPULL;
  p.Speed = GPIO_SPEED_FREQ_HIGH;
  HAL_GPIO_Init(GPIOA, &p);

  p.Pin = PIN_IR1_Pin | PIN_IR2_Pin;
  p.Mode = GPIO_MODE_INPUT;
  p.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(GPIOB, &p);
  p.Pin = PIN_PIR_Pin;
  p.Pull = GPIO_PULLDOWN;
  HAL_GPIO_Init(GPIOB, &p);
  p.Pin = PIN_DOOR_Pin;
  p.Pull = DOOR_GPIO_PULL;
  HAL_GPIO_Init(GPIOB, &p);

  HAL_GPIO_WritePin(GPIOB, PIN_LED_GREEN_Pin | PIN_LED_YELLOW_Pin |
                    PIN_LED_RED_Pin | PIN_BUZZER_Pin, GPIO_PIN_RESET);
  p.Pin = PIN_LED_GREEN_Pin | PIN_LED_YELLOW_Pin | PIN_LED_RED_Pin | PIN_BUZZER_Pin;
  p.Mode = GPIO_MODE_OUTPUT_PP;
  p.Pull = GPIO_NOPULL;
  p.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOB, &p);
  p.Pin = PIN_HEARTBEAT_Pin;
  HAL_GPIO_Init(GPIOC, &p);
}

void Error_Handler(void)
{
  __disable_irq();
  while (1) { }
}
