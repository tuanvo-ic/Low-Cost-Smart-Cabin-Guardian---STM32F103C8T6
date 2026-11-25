/**
 ******************************************************************************
 * @file    ds18b20.c
 * @brief   Driver DS18B20 1-Wire bit-bang tren PA0 (DWT 72 MHz de do thoi gian).
 *
 *  Bus 1-Wire chi co 1 day DATA, 3 day: VCC(Do) / GND(Den) / DATA(Vang).
 *  BAT BUOC co tro 4k7 tu DATA (PA0) len 3V3. STM32F1 KHONG co pull-up noi bo
 *  o che do output open-drain (GPIO_PULLUP chi co tac dung o che do input), nen
 *  neu thieu tro ngoai, bus khong len cao duoc: reset/ghi van "chay" nhung moi
 *  bit doc ve deu 0 -> bit "done" khong bao gio len 1 -> ds18b20_error = 3.
 *  1-Wire khong phai NTC; khong dau cau phan ap ADC.
 *
 *  Timing (A1): chan giu OUTPUT_OD co dinh. Ghi 1 de tha bus (open-drain),
 *  doc IDR. Khong con HAL_GPIO_Init theo tung bit. Mau doc lay ~10 us sau
 *  suon tha (datasheet DS18B20: mau trong 15 us ke tu suon xuong).
 *  Moi slot duoc bao ve bang luu/ khoi phuc PRIMASK (khong tat ngat lau).
 ******************************************************************************
 */
#include "ds18b20.h"
#include "main.h"

uint8_t ds18b20_error = 0;

#define DSB_CYCLES_PER_US    72U
#define DSB_RESET_LOW_US     480U
#define DSB_PRESENCE_WAIT_US 70U
#define DSB_PRESENCE_LOW_US  410U
#define DSB_WRITE0_LOW_US    60U
#define DSB_WRITE1_LOW_US    6U
#define DSB_SLOT_US          60U
#define DSB_RECOVERY_US      2U    /* guaranteed high recovery between slots */
#define DSB_READ_RELEASE_US  2U    /* xung low mo slot doc */
#define DSB_READ_SAMPLE_US   10U   /* lay mau sau khi tha, < 15 us datasheet */
#define DSB_IDLE_SETTLE_US   20U   /* cho bus len cao truoc khi kiem tra ranh */
#define DSB_CFG_9BIT         0x1FU /* R1R0=00 (9 bit) + 5 bit reserved = 1 */

/*
 * Tren host test, thoi gian duoc mo phong de bom dang song 1-Wire ao.
 * Tren MCU that, dung DWT.
 */
#ifdef HOST_TEST
extern void host_dsb_delay_us(uint32_t us);
#define DSB_DELAY_US(us) host_dsb_delay_us(us)
#define DSB_IRQ_SAVE()       0U
#define DSB_IRQ_DISABLE()    do { } while (0)
#define DSB_IRQ_RESTORE(s)   do { (void)(s); } while (0)
#else
static void dsb_delay_us(uint32_t us)
{
  uint32_t start = DWT->CYCCNT;
  while ((DWT->CYCCNT - start) < (us * DSB_CYCLES_PER_US)) { __NOP(); }
}
#define DSB_DELAY_US(us)     dsb_delay_us(us)
#define DSB_IRQ_SAVE()       __get_PRIMASK()
#define DSB_IRQ_DISABLE()    __disable_irq()
#define DSB_IRQ_RESTORE(s)   __set_PRIMASK(s)
#endif

/* OUTPUT_OD co dinh: ghi 1 = tha bus (tro keo len 3V3), ghi 0 = keo thap. */
static void dsb_bus_init(void)
{
  GPIO_InitTypeDef p = {0};
  p.Pin = PIN_DS18B20_Pin;
  p.Mode = GPIO_MODE_OUTPUT_OD;
  p.Pull = GPIO_NOPULL;   /* F1: pull-up noi bo khong hoat dong o che do OD */
  p.Speed = GPIO_SPEED_FREQ_HIGH;
  HAL_GPIO_Init(PIN_DS18B20_Port, &p);
  HAL_GPIO_WritePin(PIN_DS18B20_Port, PIN_DS18B20_Pin, GPIO_PIN_SET);
}

static void dsb_low(void)  { HAL_GPIO_WritePin(PIN_DS18B20_Port, PIN_DS18B20_Pin, GPIO_PIN_RESET); }
static void dsb_release(void) { HAL_GPIO_WritePin(PIN_DS18B20_Port, PIN_DS18B20_Pin, GPIO_PIN_SET); }
static uint8_t dsb_read_pin(void)
{
  return (HAL_GPIO_ReadPin(PIN_DS18B20_Port, PIN_DS18B20_Pin) == GPIO_PIN_SET) ? 1U : 0U;
}

static void dsb_write_bit(uint8_t bit)
{
  uint32_t irq = DSB_IRQ_SAVE();
  DSB_IRQ_DISABLE();
  if (bit) {
    dsb_low();
    DSB_DELAY_US(DSB_WRITE1_LOW_US);
    dsb_release();
    DSB_DELAY_US(DSB_SLOT_US - DSB_WRITE1_LOW_US);
  } else {
    dsb_low();
    DSB_DELAY_US(DSB_WRITE0_LOW_US);
    dsb_release();
    DSB_DELAY_US(DSB_SLOT_US - DSB_WRITE0_LOW_US);
  }
  DSB_DELAY_US(DSB_RECOVERY_US);
  DSB_IRQ_RESTORE(irq);
}

static void dsb_write_byte(uint8_t b)
{
  for (uint8_t i = 0; i < 8U; i++) {
    dsb_write_bit((uint8_t)(b & 0x01U));
    b >>= 1;
  }
}

static uint8_t dsb_read_bit(void)
{
  uint8_t bit;
  uint32_t irq = DSB_IRQ_SAVE();
  DSB_IRQ_DISABLE();
  dsb_low();
  DSB_DELAY_US(DSB_READ_RELEASE_US);
  dsb_release();                       /* tha bus roi moi lay mau */
  DSB_DELAY_US(DSB_READ_SAMPLE_US);
  bit = dsb_read_pin();                /* ~10 us sau suon xuong */
  DSB_DELAY_US(DSB_SLOT_US - DSB_READ_RELEASE_US - DSB_READ_SAMPLE_US);
  DSB_DELAY_US(DSB_RECOVERY_US);
  DSB_IRQ_RESTORE(irq);
  return bit;
}

static uint8_t dsb_read_byte(void)
{
  uint8_t b = 0U;
  for (uint8_t i = 0; i < 8U; i++) {
    b |= (uint8_t)(dsb_read_bit() << i);
  }
  return b;
}

/* Reset + presence detection. 1 = co thiet bi tra loi. */
static uint8_t dsb_reset(void)
{
  uint8_t presence;
  uint32_t irq = DSB_IRQ_SAVE();

  /* Bus phai CAO khi ranh (nho tro 4k7). Neu da THAP truoc khi ta keo xuong:
   * thieu tro keo len, DATA cham GND, hoac VDD/GND cam sai -> bao loi 4 de
   * khong nham voi "co presence". */
  dsb_release();
  DSB_DELAY_US(DSB_IDLE_SETTLE_US);
  if (!dsb_read_pin()) {
    ds18b20_error = 4U;
    return 0U;
  }

  DSB_IRQ_DISABLE();
  dsb_low();
  DSB_DELAY_US(DSB_RESET_LOW_US);
  dsb_release();
  DSB_DELAY_US(DSB_PRESENCE_WAIT_US);
  presence = dsb_read_pin();
  DSB_DELAY_US(DSB_PRESENCE_LOW_US);
  DSB_IRQ_RESTORE(irq);

  if (presence) {                       /* bus van cao: khong ai keo presence */
    ds18b20_error = 1U;
    return 0U;
  }
  ds18b20_error = 0U;
  return 1U;
}

/* Ap lai 9-bit (hot-plug: DS18B20 cam lai co the tro ve 12-bit). */
static uint8_t dsb_write_config_9bit(void)
{
  if (!dsb_reset()) return 0U;
  dsb_write_byte(0xCCU);                /* Skip ROM */
  dsb_write_byte(0x4EU);                /* Write scratchpad */
  dsb_write_byte(0x00U);                /* TH */
  dsb_write_byte(0x00U);                /* TL */
  dsb_write_byte(DSB_CFG_9BIT);         /* 9-bit, reserved bits = 1 */
  return 1U;
}

void ds18b20_init(void)
{
  dsb_bus_init();
  ds18b20_error = 0;
  (void)dsb_write_config_9bit();
}

static uint8_t dsb_crc8(const uint8_t *p, uint8_t n)
{
  uint8_t crc = 0U;
  for (uint8_t i = 0; i < n; i++) {
    uint8_t inbyte = p[i];
    for (uint8_t b = 0; b < 8U; b++) {
      uint8_t mix = (uint8_t)((crc ^ inbyte) & 0x01U);
      crc >>= 1;
      if (mix) crc ^= 0x8CU;
      inbyte >>= 1;
    }
  }
  return crc;
}

static uint8_t dsb_all_zero(const uint8_t *p, uint8_t n)
{
  for (uint8_t i = 0; i < n; i++) {
    if (p[i] != 0U) return 0U;
  }
  return 1U;
}

uint8_t ds18b20_start_conversion(void)
{
  /* Reapply 9-bit configuration on hot-plug, then start conversion. */
  if (!dsb_write_config_9bit()) return 0U;
  if (!dsb_reset()) return 0U;
  dsb_write_byte(0xCCU);
  dsb_write_byte(0x44U);
  return 1U;
}

/* Read all nine scratchpad bytes. The caller retries once when the CRC or
 * the all-zero bus pattern is bad. */
static uint8_t dsb_read_scratchpad(uint8_t *sp)
{
  if (!dsb_reset()) return 0U;
  dsb_write_byte(0xCCU);   /* Skip ROM */
  dsb_write_byte(0xBEU);   /* Read scratchpad */
  for (uint8_t i = 0; i < 9U; i++) sp[i] = dsb_read_byte();
  return 1U;
}

static uint8_t dsb_scratchpad_ok(const uint8_t *sp)
{
  /* Bus ket LOW co the tra ve scratchpad toan 0 voi CRC 0: phai tu choi. */
  if (dsb_all_zero(sp, 9U)) return 0U;
  return (uint8_t)(dsb_crc8(sp, 8U) == sp[8]);
}

/* One read time slot: 0 = conversion still running, 1 = done. */
uint8_t ds18b20_conversion_done(void)
{
  return dsb_read_bit();
}

uint8_t ds18b20_read_result(float *temp_c)
{
  uint8_t sp[9];
  uint16_t raw;
  int16_t sraw;

  if (temp_c == 0) { ds18b20_error = 3U; return 0U; }

  /* Read after the caller has allowed at least DS18B20_CONVERT_MS to pass. */
  if (!dsb_read_scratchpad(sp)) return 0U;

  if (!dsb_scratchpad_ok(sp)) {
    /* One retry is allowed for a corrupted first scratchpad read. */
    if (!dsb_read_scratchpad(sp)) return 0U;
    if (!dsb_scratchpad_ok(sp)) { ds18b20_error = 2U; return 0U; }
  }

  raw = (uint16_t)(((uint16_t)sp[1] << 8) | sp[0]);

  /* 0x0550 = 85.0 C la gia tri power-on/reset, khong phai nhiet do that. */
  if (raw == 0x0550U) { ds18b20_error = 5U; return 0U; }   /* 85 C: chua chuyen doi */

  sraw = (int16_t)raw;
  /* DS18B20 hop le trong khoang -55..+125 C. */
  if (sraw < (int16_t)(-55 * 16) || sraw > (int16_t)(125 * 16)) {
    ds18b20_error = 3U;
    return 0U;
  }

  *temp_c = (float)sraw / 16.0f;
  ds18b20_error = 0U;
  return 1U;
}
