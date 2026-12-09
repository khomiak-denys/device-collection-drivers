/*
 * bmp280.h - Portable C99 driver for Bosch BMP280 digital pressure & temperature sensor (I2C)
 *
 * Pure C99 with hardware access solely through hal_if.h callbacks (hal_i2c_t, hal_time_t).
 * Reference: BMP280.PDF (Bosch Sensortec BST-BMP280-DS001-19 Rev. 1.19).
 * Supply: VDD = 1.71..3.6 V, VDDIO = 1.2..3.6 V (NOT 5 V tolerant).
 * I2C addresses: 0x76 (SDO=GND, default) or 0x77 (SDO=VDDIO), CSB tied to VDDIO.
 */
#ifndef BMP280_H
#define BMP280_H

#include <stdbool.h>
#include <stdint.h>
#include "hal_if.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BMP280_ADDR_LOW       0x76u /* SDO = GND (default) */
#define BMP280_ADDR_HIGH      0x77u /* SDO = VDDIO */
#define BMP280_CHIP_ID        0x58u /* Register 0xD0 (BMP280) */
#define BMP280_BME280_CHIP_ID 0x60u /* Register 0xD0 (BME280, compatible T/P) */
#define BMP280_SOFT_RESET_CMD 0xB6u /* Register 0xE0 */

/* Register map (BMP280.PDF Table 18, p. 24) */
#define BMP280_REG_CALIB_START 0x88u /* 24 bytes: 0x88..0x9F */
#define BMP280_REG_DIG_H1      0xA1u /* BME280 humidity calib */
#define BMP280_REG_ID          0xD0u
#define BMP280_REG_RESET       0xE0u
#define BMP280_REG_CALIB_H_START 0xE1u /* 7 bytes: 0xE1..0xE7 */
#define BMP280_REG_CTRL_HUM    0xF2u /* BME280 humidity oversampling */
#define BMP280_REG_STATUS      0xF3u
#define BMP280_REG_CTRL_MEAS   0xF4u
#define BMP280_REG_CONFIG      0xF5u
#define BMP280_REG_PRESS_MSB   0xF7u /* 6 bytes (BMP280) or 8 bytes (BME280) */

/* Power modes (Table 10, p. 15) */
typedef enum {
    BMP280_MODE_SLEEP  = 0x00u,
    BMP280_MODE_FORCED = 0x01u,
    BMP280_MODE_NORMAL = 0x03u,
} bmp280_mode_t;

/* Oversampling settings (Tables 21-22, pp. 25-26) */
typedef enum {
    BMP280_OSRS_SKIP = 0x00u,
    BMP280_OSRS_X1   = 0x01u,
    BMP280_OSRS_X2   = 0x02u,
    BMP280_OSRS_X4   = 0x03u,
    BMP280_OSRS_X8   = 0x04u,
    BMP280_OSRS_X16  = 0x05u,
} bmp280_osrs_t;

/* IIR filter coefficient (Table 6 & Table 23, pp. 14, 26) */
typedef enum {
    BMP280_FILTER_OFF = 0x00u,
    BMP280_FILTER_2   = 0x01u,
    BMP280_FILTER_4   = 0x02u,
    BMP280_FILTER_8   = 0x03u,
    BMP280_FILTER_16  = 0x04u,
} bmp280_filter_t;

/* Standby time in normal mode (Table 11, p. 17) */
typedef enum {
    BMP280_STANDBY_0_5_MS  = 0x00u,
    BMP280_STANDBY_62_5_MS = 0x01u,
    BMP280_STANDBY_125_MS  = 0x02u,
    BMP280_STANDBY_250_MS  = 0x03u,
    BMP280_STANDBY_500_MS  = 0x04u,
    BMP280_STANDBY_1000_MS = 0x05u,
    BMP280_STANDBY_2000_MS = 0x06u,
    BMP280_STANDBY_4000_MS = 0x07u,
} bmp280_standby_t;

typedef struct {
    uint16_t dig_T1;
    int16_t  dig_T2;
    int16_t  dig_T3;
    uint16_t dig_P1;
    int16_t  dig_P2;
    int16_t  dig_P3;
    int16_t  dig_P4;
    int16_t  dig_P5;
    int16_t  dig_P6;
    int16_t  dig_P7;
    int16_t  dig_P8;
    int16_t  dig_P9;
    uint8_t  dig_H1;
    int16_t  dig_H2;
    uint8_t  dig_H3;
    int16_t  dig_H4;
    int16_t  dig_H5;
    int8_t   dig_H6;
} bmp280_calib_t;

typedef struct {
    hal_i2c_t i2c;
    hal_time_t time;
    uint8_t addr;
    uint8_t chip_id;
    bool has_humidity;
    bmp280_calib_t calib;
    int32_t t_fine;
    uint8_t osrs_t;
    uint8_t osrs_p;
    uint8_t osrs_h;
    uint8_t mode;
} bmp280_t;

typedef struct {
    int32_t  temp_c_x100;       /* Temperature in 0.01 degC (e.g. 2508 = 25.08 degC) */
    uint32_t pressure_pa_q24_8; /* Pressure in Pa * 256 (Q24.8 fixed-point) */
    uint32_t humidity_q22_10;   /* Relative humidity * 1024 (BME280 only; 0 on BMP280) */
    float    temp_c;            /* Temperature in degC */
    float    pressure_pa;       /* Pressure in Pa */
    float    pressure_hpa;      /* Pressure in hPa (= mbar) */
    float    pressure_mmhg;     /* Pressure in mmHg */
    float    humidity_pct;      /* Relative humidity in %RH (0.0f if has_humidity == false) */
} bmp280_reading_t;

/*
 * Initialize BMP280 over I2C: soft-resets, checks chip ID (0x58), reads NVM calibration
 * coefficients (0x88..0x9F), and configures Normal mode (osrs_t=x2, osrs_p=x16, filter=4, t_sb=62.5 ms).
 */
bool bmp280_init(bmp280_t *dev, hal_i2c_t i2c, hal_time_t time_if, uint8_t addr7);

bool bmp280_read_id(const bmp280_t *dev, uint8_t *out_id);
bool bmp280_soft_reset(const bmp280_t *dev);
bool bmp280_is_measuring(const bmp280_t *dev, bool *out_measuring);

bool bmp280_configure(bmp280_t *dev, bmp280_mode_t mode,
                      bmp280_osrs_t osrs_t, bmp280_osrs_t osrs_p,
                      bmp280_filter_t filter, bmp280_standby_t standby);

/* Trigger a single forced measurement using the current osrs_t/osrs_p and wait for completion. */
bool bmp280_trigger_forced(bmp280_t *dev);

/* Burst-read raw 20-bit uncompensated ADC values (0xF7..0xFC, Section 3.9). */
bool bmp280_read_raw(const bmp280_t *dev, int32_t *out_adc_t, int32_t *out_adc_p);

/* Compensate raw 20-bit ADC values using Bosch Section 3.11.3 integer formulas. */
void bmp280_compensate(bmp280_t *dev, int32_t adc_t, int32_t adc_p, bmp280_reading_t *out);

/* Read and compensate temperature & pressure (triggers forced conversion if in SLEEP mode). */
bool bmp280_read(bmp280_t *dev, bmp280_reading_t *out);

#ifdef __cplusplus
}
#endif

#endif /* BMP280_H */
