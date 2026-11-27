/* Host-side bit-level checks for the bit-banged sensor drivers.
 * The DHT11 waveform is generated from a test frame; the DS18B20 1-Wire
 * transport will be added with its conversion/CRC tests. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "main.h"
#include "dht11.h"
#include "ds18b20.h"

static uint8_t pin[3][16];
static uint32_t sim_us;
static uint32_t dht_release_us;
static uint8_t dht_active;
static uint8_t dht_bytes[5];
static unsigned pass_n, fail_n;

/* DS18B20 1-Wire slave simulation. */
static uint32_t ds_low_start_us;
static uint32_t ds_presence_release_us;
static uint32_t ds_read_release_us;
static uint8_t ds_master_low, ds_presence_active, ds_read_active;
static uint8_t ds_command, ds_bit_count, ds_write_cfg_count;
static uint8_t ds_read_mode, ds_read_buf[9], ds_read_index;
static uint8_t ds_scratch[9];
static uint8_t ds_done, ds_bad_reads;
static unsigned ds_read_attempts;

static int port_id(GPIO_TypeDef *port)
{
  return port == GPIOA ? 0 : port == GPIOB ? 1 : 2;
}

static void set_pin(GPIO_TypeDef *port, uint16_t bit, int high)
{
  for (unsigned k = 0; k < 16U; k++)
    if (bit & (1U << k)) pin[port_id(port)][k] = (uint8_t)high;
}

static void check(const char *name, int ok)
{
  if (ok) pass_n++; else fail_n++;
  printf("%s | %s\n", ok ? "PASS" : "FAIL", name);
}

static uint8_t dht_wave(uint32_t t)
{
  /* 20 us idle high, 80 us sensor low, 80 us sensor high, then 40 bits. */
  if (t < 20U) return 1U;
  if (t < 100U) return 0U;
  if (t < 180U) return 1U;

  t -= 180U;
  for (unsigned i = 0; i < 40U; i++) {
    uint8_t bit = (uint8_t)((dht_bytes[i / 8U] >> (7U - (i % 8U))) & 1U);
    uint32_t high_us = bit ? 70U : 26U;

    if (t < 50U) return 0U;
    t -= 50U;
    if (t < high_us) return 1U;
    t -= high_us;
  }
  /* Final 50 us low release, then idle high. */
  if (t < 50U) return 0U;
  return 1U;
}

static void dht_update(void)
{
  if (!dht_active) return;
  set_pin(PIN_TEMP_Port, PIN_TEMP_Pin,
          dht_wave(sim_us - dht_release_us) ? 1 : 0);
}

static uint8_t ds_crc8(const uint8_t *p, uint8_t n)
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

static void ds_set_temp_raw(uint16_t raw)
{
  memset(ds_scratch, 0, sizeof(ds_scratch));
  ds_scratch[0] = (uint8_t)(raw & 0xFFU);
  ds_scratch[1] = (uint8_t)(raw >> 8);
  ds_scratch[2] = 0x4BU;       /* TH */
  ds_scratch[3] = 0x46U;       /* TL */
  ds_scratch[8] = ds_crc8(ds_scratch, 8U);
}

static void ds_process_command(uint8_t b)
{
  if (ds_write_cfg_count) {
    ds_write_cfg_count--;
    return;
  }
  if (b == 0xCCU) return;       /* Skip ROM */
  if (b == 0x4EU) {             /* Write scratchpad: TH, TL, config */
    ds_write_cfg_count = 3U;
    return;
  }
  if (b == 0x44U) {             /* Start conversion */
    ds_done = 0U;
    return;
  }
  if (b == 0xBEU) {             /* Read scratchpad */
    memcpy(ds_read_buf, ds_scratch, sizeof(ds_read_buf));
    if (ds_bad_reads) {
      ds_read_buf[0] ^= 0x01U;  /* Corrupt one byte but keep a valid-looking frame. */
      ds_bad_reads--;
    }
    ds_read_mode = 1U;
    ds_read_index = 0U;
    ds_read_attempts++;
  }
}

static void ds_bus_release_if_due(void)
{
  if (ds_master_low) return;
  if (ds_presence_active && sim_us >= ds_presence_release_us) {
    ds_presence_active = 0U;
    set_pin(PIN_DS18B20_Port, PIN_DS18B20_Pin, 1);
  }
  if (ds_read_active && sim_us >= ds_read_release_us) {
    ds_read_active = 0U;
    set_pin(PIN_DS18B20_Port, PIN_DS18B20_Pin, 1);
  }
}

static void ds_process_low(uint32_t low_us)
{
  if (low_us >= 400U) {                 /* Reset/presence */
    ds_command = 0U;
    ds_bit_count = 0U;
    ds_write_cfg_count = 0U;
    ds_read_mode = 0U;
    ds_read_index = 0U;
    set_pin(PIN_DS18B20_Port, PIN_DS18B20_Pin, 0);
    ds_presence_active = 1U;
    ds_presence_release_us = sim_us + 120U;
    return;
  }

  if (low_us <= 3U) {                   /* Read time slot */
    uint8_t bit;
    if (ds_read_mode && ds_read_index < 72U) {
      bit = (uint8_t)((ds_read_buf[ds_read_index / 8U] >>
                       (ds_read_index % 8U)) & 1U);
      ds_read_index++;
    } else {
      bit = ds_done;                    /* Conversion-done read slot */
    }
    set_pin(PIN_DS18B20_Port, PIN_DS18B20_Pin, bit);
    ds_read_active = (uint8_t)!bit;
    ds_read_release_us = sim_us + 45U;
    return;
  }

  /* Write slots: short low = 1, long low = 0. */
  if (low_us < 20U) ds_command |= (uint8_t)(1U << ds_bit_count);
  ds_bit_count++;
  if (ds_bit_count >= 8U) {
    ds_process_command(ds_command);
    ds_command = 0U;
    ds_bit_count = 0U;
  }
}

void host_dht_delay_us(uint32_t us)
{
  sim_us += us;
  dht_update();
}

uint32_t host_dht_cycles(void)
{
  sim_us += 1U;
  dht_update();
  return sim_us * 72U;
}

void host_dsb_delay_us(uint32_t us)
{
  sim_us += us;
  ds_bus_release_if_due();
}

GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef *port, uint16_t bit)
{
  return pin[port_id(port)][__builtin_ctz((unsigned)bit)] ?
         GPIO_PIN_SET : GPIO_PIN_RESET;
}

void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint16_t bits, GPIO_PinState state)
{
  for (unsigned k = 0; k < 16U; k++) {
    if (!(bits & (1U << k))) continue;
    pin[port_id(port)][k] = (uint8_t)(state == GPIO_PIN_SET);
  }
  if (port == PIN_TEMP_Port && (bits & PIN_TEMP_Pin)) {
    if (state == GPIO_PIN_SET) {
      dht_release_us = sim_us;
      dht_active = 1U;
    } else {
      dht_active = 0U;
    }
  }
  if (port == PIN_DS18B20_Port && (bits & PIN_DS18B20_Pin)) {
    if (state == GPIO_PIN_RESET) {
      if (!ds_master_low) {
        ds_low_start_us = sim_us;
        ds_master_low = 1U;
      }
    } else if (ds_master_low) {
      uint32_t low_us = sim_us - ds_low_start_us;
      ds_master_low = 0U;
      ds_process_low(low_us);
    }
  }
}

void HAL_GPIO_Init(GPIO_TypeDef *port, GPIO_InitTypeDef *cfg)
{
  (void)port;
  (void)cfg;
}

void HAL_GPIO_TogglePin(GPIO_TypeDef *port, uint16_t bit)
{
  pin[port_id(port)][__builtin_ctz((unsigned)bit)] ^= 1U;
}

void HAL_Delay(uint32_t ms)
{
  (void)ms;
}

static void fixture(void)
{
  memset(pin, 0, sizeof(pin));
  set_pin(PIN_TEMP_Port, PIN_TEMP_Pin, 1);
  sim_us = 0U;
  dht_release_us = 0U;
  dht_active = 0U;
  memset(dht_bytes, 0, sizeof(dht_bytes));
}

static void dht_frame(uint8_t humidity, uint8_t hum_dec,
                      uint8_t temperature, uint8_t temp_dec)
{
  dht_bytes[0] = humidity;
  dht_bytes[1] = hum_dec;
  dht_bytes[2] = temperature;
  dht_bytes[3] = temp_dec;
  dht_bytes[4] = (uint8_t)(humidity + hum_dec + temperature + temp_dec);
}

static void ds_fixture(void)
{
  memset(pin, 0, sizeof(pin));
  set_pin(PIN_TEMP_Port, PIN_TEMP_Pin, 1);
  set_pin(PIN_DS18B20_Port, PIN_DS18B20_Pin, 1);
  sim_us = 0U;
  ds_low_start_us = 0U;
  ds_presence_release_us = 0U;
  ds_read_release_us = 0U;
  ds_master_low = ds_presence_active = ds_read_active = 0U;
  ds_command = ds_bit_count = ds_write_cfg_count = 0U;
  ds_read_mode = ds_read_index = 0U;
  ds_bad_reads = 0U;
  ds_done = 0U;
  ds_read_attempts = 0U;
  ds_set_temp_raw(0x0190U);      /* 25.0 C */
  ds18b20_init();
}

int main(void)
{
  float t = 0.0f, h = 0.0f;

  ds_fixture();
  check("DS18B20 start conversion accepted",
        ds18b20_start_conversion() && ds_done == 0U);
  check("DS18B20 conversion_done reports busy",
        !ds18b20_conversion_done());
  ds_done = 1U;
  check("DS18B20 conversion_done reports done",
        ds18b20_conversion_done());

  ds_fixture();
  ds_bad_reads = 1U;
  ds_read_attempts = 0U;
  t = 0.0f;
  check("DS18B20 retries one bad CRC",
        ds18b20_read_result(&t) && t == 25.0f &&
        ds_read_attempts == 2U && ds18b20_error == 0U);

  ds_fixture();
  ds_bad_reads = 2U;
  ds_read_attempts = 0U;
  t = 0.0f;
  check("DS18B20 rejects a second bad CRC",
        !ds18b20_read_result(&t) && ds_read_attempts == 2U &&
        ds18b20_error == 2U);

  /* Non-zero decimal bytes must no longer reject the sample. Temperature is
   * always data[2]; humidity is data[0]. */
  fixture();
  dht_frame(55U, 0x35U, 30U, 0x7AU);
  check("DHT11 accepts non-zero data[1]/data[3]",
        dht11_read(&t, &h) && t == 30.0f && h == 55.0f && dht11_error == 0U);

  fixture();
  dht_frame(55U, 0U, 30U, 0U);
  dht_bytes[4] ^= 0x01U;
  check("DHT11 still rejects bad checksum",
        !dht11_read(&t, &h) && dht11_error == 4U);

  fixture();
  dht_frame(101U, 0U, 30U, 0U);
  check("DHT11 rejects humidity above 100 %",
        !dht11_read(&t, &h) && dht11_error == 5U);

  printf("TOTAL: %u passed, %u failed\n", pass_n, fail_n);
  return fail_n ? 1 : 0;
}
