/**
 ******************************************************************************
 * @file    dht11.c
 * @brief   Driver DHT11 bit-bang tren PA7 (dong bo thoi gian bang DWT 72 MHz).
 *
 *  - Xung bat dau: MCU keo DATA xuong THAP >= 18 ms roi tha (ngat van bat binh thuong).
 *  - Chi tat ngat khi doc 40 bit (do rong xung phai chinh xac).
 *  - Checksum = tong 4 byte dau (khong phai CRC8 cua DS18B20).
 *  - DHT11 yeu cau KHONG doc qua 1 lan/giay -> scheduler doc moi 5 s.
 *  - Nhiet do > 50 C (ngoai dai DHT11) duoc coi la "bao hoa": hop le,
 *    giam ve 50.0 C va bat co dht11_saturated (khong tinh la loi cam bien).
 *  - Gia tri rac (checksum sai, do am > 100 %, timeout bit) bi tu choi.
 *    Byte thap phan cua do am/nhiet do khong con bi loai: mot so module
 *    DHT11/clone tra ve byte thap phan khac 0, nhung nhiet do van lay data[2].
 ******************************************************************************
 */
#include "dht11.h"
#include "main.h"

/* 1=khong keo thap, 2=khong keo cao, 3=timeout bit, 4=checksum sai, 5=ngoai mien */
uint8_t dht11_error = 0;
uint8_t dht11_saturated = 0;

/* --- macros thao tac chan DATA (PA7) --- */
#define DHT_OUT() do { GPIO_InitTypeDef p = {0}; \
    p.Pin = PIN_TEMP_Pin; p.Mode = GPIO_MODE_OUTPUT_OD; p.Pull = GPIO_PULLUP; \
    p.Speed = GPIO_SPEED_FREQ_HIGH; HAL_GPIO_Init(PIN_TEMP_Port, &p); } while (0)

#define DHT_IN()  do { GPIO_InitTypeDef p = {0}; \
    p.Pin = PIN_TEMP_Pin; p.Mode = GPIO_MODE_INPUT; p.Pull = GPIO_PULLUP; \
    HAL_GPIO_Init(PIN_TEMP_Port, &p); } while (0)

#define DHT_LOW()  HAL_GPIO_WritePin(PIN_TEMP_Port, PIN_TEMP_Pin, GPIO_PIN_RESET)
#define DHT_HIGH() HAL_GPIO_WritePin(PIN_TEMP_Port, PIN_TEMP_Pin, GPIO_PIN_SET)
#define DHT_READ() (HAL_GPIO_ReadPin(PIN_TEMP_Port, PIN_TEMP_Pin) == GPIO_PIN_SET)

#define DHT_CYCLES_PER_US     72U
#define DHT_TIMEOUT_CYCLES    200000U                    /* ~2,8 ms cho moi cho doi */
#define DHT_RESPONSE_CYCLES   (100U * DHT_CYCLES_PER_US) /* 100 us cho sensor dap */
#define DHT_BIT_THRESHOLD_US  45U   /* xung CAO > 45 us = bit '1' (26..28 us / 70 us) */

#ifdef HOST_TEST
extern void host_dht_delay_us(uint32_t us);
extern uint32_t host_dht_cycles(void);
#define DHT_DELAY_US(us) host_dht_delay_us(us)
#define DWT_CYCCNT_NOW()       host_dht_cycles()
#define DWT_CYCCNT_ELAPSED(t0) (host_dht_cycles() - (t0))
#define DHT_IRQ_SAVE()      0U
#define DHT_IRQ_DISABLE()   do { } while (0)
#define DHT_IRQ_RESTORE(s)  do { (void)(s); } while (0)
#else
static void dht_delay_us(uint32_t us)
{
  uint32_t start = DWT->CYCCNT;
  while ((DWT->CYCCNT - start) < (us * DHT_CYCLES_PER_US)) { __NOP(); }
}
#define DHT_DELAY_US(us)     dht_delay_us(us)
#define DWT_CYCCNT_NOW()       (DWT->CYCCNT)
#define DWT_CYCCNT_ELAPSED(t0) (DWT->CYCCNT - (t0))
#define DHT_IRQ_SAVE()       __get_PRIMASK()
#define DHT_IRQ_DISABLE()    __disable_irq()
#define DHT_IRQ_RESTORE(s)   __set_PRIMASK(s)
#endif

uint8_t dht11_read(float *temp_c, float *humidity)
{
  uint8_t  data[5] = {0, 0, 0, 0, 0};
  uint8_t  ok = 0;
  uint32_t irq_state;
  uint32_t t0;
  uint8_t  i;
  float    t_val;
  float    h_val;

  if (temp_c == 0 || humidity == 0) { dht11_error = 3U; return 0U; }
  dht11_error = 0U;
  dht11_saturated = 0U;

  /* ---- 1. Xung bat dau: keo DATA thap >= 18 ms roi tha ---- */
  DHT_OUT();
  DHT_LOW();
  DHT_DELAY_US(18000);
  DHT_HIGH();                 /* tha keo (open-drain) */
  DHT_IN();

  /* ---- 2. Bat ngat khi doc bit ---- */
  irq_state = DHT_IRQ_SAVE();
  DHT_IRQ_DISABLE();

  /* Sensor keo DATA xuong THAP ~80 us (cho toi da 100 us) */
  t0 = DWT_CYCCNT_NOW();
  while (DHT_READ()) {
    if (DWT_CYCCNT_ELAPSED(t0) > DHT_RESPONSE_CYCLES) { dht11_error = 1U; goto done; }
  }

  /* Sensor tha keo (80 us THAP) roi keo CAO 80 us */
  t0 = DWT_CYCCNT_NOW();
  while (!DHT_READ()) {
    if (DWT_CYCCNT_ELAPSED(t0) > DHT_TIMEOUT_CYCLES) { dht11_error = 2U; goto done; }
  }

  /* ---- 3. Doc 40 bit ---- */
  for (i = 0; i < 40U; i++) {
    /* cho duong xuong THAP (bat dau bit) */
    t0 = DWT_CYCCNT_NOW();
    while (DHT_READ()) {
      if (DWT_CYCCNT_ELAPSED(t0) > DHT_TIMEOUT_CYCLES) { dht11_error = 3U; goto done; }
    }
    /* cho duong len CAO */
    t0 = DWT_CYCCNT_NOW();
    while (!DHT_READ()) {
      if (DWT_CYCCNT_ELAPSED(t0) > DHT_TIMEOUT_CYCLES) { dht11_error = 3U; goto done; }
    }
    /* do do rong xung CAO; ket thuc bit cuoi ma con HIGH = timeout -> loi ngay */
    t0 = DWT_CYCCNT_NOW();
    while (DHT_READ()) {
      if (DWT_CYCCNT_ELAPSED(t0) > DHT_TIMEOUT_CYCLES) { dht11_error = 3U; goto done; }
    }
    {
      uint32_t width = DWT_CYCCNT_ELAPSED(t0);
      data[i / 8U] <<= 1;
      if (width > (DHT_BIT_THRESHOLD_US * DHT_CYCLES_PER_US)) { data[i / 8U] |= 0x01U; }
    }
  }

  /* ---- 4. Kiem tra checksum + mien gia tri ---- */
  if ((uint8_t)(data[0] + data[1] + data[2] + data[3]) != data[4]) {
    dht11_error = 4U;   /* checksum sai */
    goto done;
  }
  /* DHT11: do am 0..100 %; nhiet do lay data[2]. Byte thap phan data[1]
   * va data[3] duoc bo qua vi mot so module/clone tra ve gia tri khac 0. */
  if (data[0] > 100U) {
    dht11_error = 5U;
    goto done;
  }

  h_val = (float)data[0];
  t_val = (float)data[2];
  if (t_val > 50.0f) {
    /* Ngoai dai DHT11 nhung van la tin hieu nong: bao hoa, khong phai loi. */
    t_val = 50.0f;
    dht11_saturated = 1U;
  }
  *humidity = h_val;
  *temp_c   = t_val;
  ok = 1;

done:
  DHT_IRQ_RESTORE(irq_state);
  return ok;
}
