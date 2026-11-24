/**
 ******************************************************************************
 * @file    dht11.h
 * @brief   Driver DHT11 (cam bien nhiet do - do am) tren PA7.
 *
 *  Giao thuc DHT11 KHAC hoàn toan DS18B20 (khong phai 1-Wire chuan):
 *    - MCU keo DATA xuong thap >= 18 ms (bat dau)
 *    - Sensor keo thap 80 us, keo cao 80 us
 *    - 40 bit: moi bit co 50 us THAP + (26..28 us CAO = '0') hoac (70 us CAO = '1')
 *    - 5 byte: [0] do am nguyen, [1] do am thap phan, [2] nhiet do nguyen,
 *              [3] nhiet do thap phan, [4] checksum = tong 4 byte dau
 *
 *  Can tro keo 4,7-10 kΩ len 3V3 tren DATA (firmware cung bat pull-up noi bo).
 ******************************************************************************
 */
#ifndef __DHT11_H
#define __DHT11_H

#include <stdint.h>

/* 1 = doc thanh cong (nhiet do + do am), 0 = loi/khong phan hoi */
uint8_t dht11_read(float *temp_c, float *humidity);

/* Ma loi: 0 = ok, 1 = khong co phan hoi, 2 = khong keo cao, 3 = timeout bit,
 *        4 = checksum sai, 5 = ngoai mien gia tri */
extern uint8_t dht11_error;

/* 1 = mau hop le nhung nhiet do doc duoc > 50 C: giam ve 50.0 C (bao hoa),
 * khong phai loi cam bien. */
extern uint8_t dht11_saturated;

#endif /* __DHT11_H */
