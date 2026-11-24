#ifndef __DS18B20_H
#define __DS18B20_H
#include <stdint.h>
void ds18b20_init(void);
uint8_t ds18b20_start_conversion(void);
uint8_t ds18b20_conversion_done(void);
uint8_t ds18b20_read_result(float *temp_c);
/* 0=ok, 1=khong co presence, 2=CRC sai/scratchpad toan 0, 3=timeout bit done/ngoai dai,
 * 4=bus THAP khi ranh (thieu tro 4k7, DATA cham GND, cam sai VDD/GND),
 * 5=doc ra 85 C (gia tri reset: cam bien song nhung KHONG chuyen doi duoc -> VDD chua cap 3V3) */
extern uint8_t ds18b20_error;
#endif
