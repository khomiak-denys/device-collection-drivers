/*
 * bmp280.c - Portable C99 driver for Bosch BMP280 digital pressure & temperature sensor
 *
 * Reference: BMP280.PDF (Bosch Sensortec BST-BMP280-DS001-19 Rev. 1.19)
 *   - Calibration parameters 0x88..0x9F: Section 3.11.2, Table 17 (p. 21)
 *   - Compensation formulas (32-bit T, 64-bit P): Section 3.11.3 (p. 22)
 *   - Burst readout 0xF7..0xFC: Section 3.9 (p. 19)
 */
#include <stddef.h>
#include "bmp280.h"

#define BMP280_STATUS_MEASURING 0x08u /* bit 3 */
#define BMP280_STATUS_IM_UPDATE 0x01u /* bit 0 */

static void delay_ms_safe(const bmp280_t *dev, uint32_t ms) {
    if (dev->time.delay_ms != NULL) {
        dev->time.delay_ms(ms);
    } else if (dev->time.delay_us != NULL) {
        dev->time.delay_us(ms * 1000u);
    }
}

static bool write_reg(const bmp280_t *dev, uint8_t reg, uint8_t val) {
    uint8_t buf[2] = {reg, val};
    if (dev->i2c.write == NULL) {
        return false;
    }
    return dev->i2c.write(dev->i2c.ctx, dev->addr, buf, sizeof(buf));
}

static bool read_regs(const bmp280_t *dev, uint8_t reg, uint8_t *buf, size_t len) {
    if (dev->i2c.mem_read != NULL) {
        return dev->i2c.mem_read(dev->i2c.ctx, dev->addr, reg, buf, len);
    }
    return false;
}

static uint16_t u16_le(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static int16_t s16_le(const uint8_t *p) {
    return (int16_t)u16_le(p);
}

static bool load_calibration(bmp280_t *dev) {
    uint8_t c[24];
    if (!read_regs(dev, BMP280_REG_CALIB_START, c, sizeof(c))) {
        return false;
    }

    dev->calib.dig_T1 = u16_le(&c[0]);
    dev->calib.dig_T2 = s16_le(&c[2]);
    dev->calib.dig_T3 = s16_le(&c[4]);
    dev->calib.dig_P1 = u16_le(&c[6]);
    dev->calib.dig_P2 = s16_le(&c[8]);
    dev->calib.dig_P3 = s16_le(&c[10]);
    dev->calib.dig_P4 = s16_le(&c[12]);
    dev->calib.dig_P5 = s16_le(&c[14]);
    dev->calib.dig_P6 = s16_le(&c[16]);
    dev->calib.dig_P7 = s16_le(&c[18]);
    dev->calib.dig_P8 = s16_le(&c[20]);
    dev->calib.dig_P9 = s16_le(&c[22]);

    if (dev->has_humidity) {
        uint8_t h1 = 0u;
        uint8_t h[7];
        if (!read_regs(dev, BMP280_REG_DIG_H1, &h1, 1u) ||
            !read_regs(dev, BMP280_REG_CALIB_H_START, h, sizeof(h))) {
            return false;
        }
        dev->calib.dig_H1 = h1;
        dev->calib.dig_H2 = s16_le(&h[0]);
        dev->calib.dig_H3 = h[2];
        /* 12-bit signed coefficients split across 0xE4..0xE6 (sign-extend bit 11) */
        dev->calib.dig_H4 = (int16_t)(((int16_t)(int8_t)h[3] << 4) | (int16_t)(h[4] & 0x0Fu));
        dev->calib.dig_H5 = (int16_t)(((int16_t)(int8_t)h[5] << 4) | (int16_t)((h[4] >> 4) & 0x0Fu));
        dev->calib.dig_H6 = (int8_t)h[6];
    }
    return true;
}

bool bmp280_read_id(const bmp280_t *dev, uint8_t *out_id) {
    if (dev == NULL || out_id == NULL) {
        return false;
    }
    return read_regs(dev, BMP280_REG_ID, out_id, 1u);
}

bool bmp280_soft_reset(const bmp280_t *dev) {
    uint8_t status = 0u;

    if (dev == NULL || !write_reg(dev, BMP280_REG_RESET, BMP280_SOFT_RESET_CMD)) {
        return false;
    }

    /* Table 2 (p. 8): start-up time tstartup = 2 ms; wait for NVM copy (im_update == 0) */
    delay_ms_safe(dev, 3u);
    for (uint8_t i = 0u; i < 20u; i++) {
        if (!read_regs(dev, BMP280_REG_STATUS, &status, 1u)) {
            return false;
        }
        if ((status & BMP280_STATUS_IM_UPDATE) == 0u) {
            return true;
        }
        delay_ms_safe(dev, 2u);
    }
    return false;
}

bool bmp280_is_measuring(const bmp280_t *dev, bool *out_measuring) {
    uint8_t status = 0u;
    if (dev == NULL || out_measuring == NULL) {
        return false;
    }
    if (!read_regs(dev, BMP280_REG_STATUS, &status, 1u)) {
        return false;
    }
    *out_measuring = (status & BMP280_STATUS_MEASURING) != 0u;
    return true;
}

bool bmp280_configure(bmp280_t *dev, bmp280_mode_t mode,
                      bmp280_osrs_t osrs_t, bmp280_osrs_t osrs_p,
                      bmp280_filter_t filter, bmp280_standby_t standby) {
    uint8_t ctrl_meas;
    uint8_t config;

    if (dev == NULL) {
        return false;
    }

    /* Section 4.3.5 (p. 26): writes to config in normal mode may be ignored -> enter sleep first */
    if (!write_reg(dev, BMP280_REG_CTRL_MEAS, (uint8_t)BMP280_MODE_SLEEP)) {
        return false;
    }

    if (dev->has_humidity) {
        /* BME280: ctrl_hum (0xF2) must be written before ctrl_meas (0xF4) */
        if (!write_reg(dev, BMP280_REG_CTRL_HUM, (uint8_t)(dev->osrs_h & 0x07u))) {
            return false;
        }
    }

    config = (uint8_t)((((uint8_t)standby & 0x07u) << 5) | (((uint8_t)filter & 0x07u) << 2));
    if (!write_reg(dev, BMP280_REG_CONFIG, config)) {
        return false;
    }

    ctrl_meas = (uint8_t)((((uint8_t)osrs_t & 0x07u) << 5) |
                          (((uint8_t)osrs_p & 0x07u) << 2) |
                          ((uint8_t)mode & 0x03u));
    if (!write_reg(dev, BMP280_REG_CTRL_MEAS, ctrl_meas)) {
        return false;
    }

    dev->osrs_t = (uint8_t)osrs_t & 0x07u;
    dev->osrs_p = (uint8_t)osrs_p & 0x07u;
    dev->mode = (uint8_t)mode & 0x03u;
    return true;
}

bool bmp280_init(bmp280_t *dev, hal_i2c_t i2c, hal_time_t time_if, uint8_t addr7) {
    uint8_t chip_id = 0u;

    if (dev == NULL || i2c.write == NULL || i2c.mem_read == NULL) {
        return false;
    }

    dev->i2c = i2c;
    dev->time = time_if;
    dev->addr = addr7 ? addr7 : BMP280_ADDR_LOW;
    dev->t_fine = 0;

    if (!bmp280_read_id(dev, &chip_id) ||
        (chip_id != BMP280_CHIP_ID && chip_id != BMP280_BME280_CHIP_ID)) {
        return false;
    }
    dev->chip_id = chip_id;
    dev->has_humidity = (chip_id == BMP280_BME280_CHIP_ID);
    dev->osrs_h = (uint8_t)BMP280_OSRS_X1;
    if (!bmp280_soft_reset(dev)) {
        return false;
    }
    if (!load_calibration(dev)) {
        return false;
    }

    /* Table 7 (p. 14): Handheld low-power preset: Normal, osrs_p=x16, osrs_t=x2, filter=4, 62.5 ms */
    return bmp280_configure(dev, BMP280_MODE_NORMAL,
                            BMP280_OSRS_X2, BMP280_OSRS_X16,
                            BMP280_FILTER_4, BMP280_STANDBY_62_5_MS);
}

bool bmp280_trigger_forced(bmp280_t *dev) {
    uint8_t ctrl_meas;
    bool measuring = true;

    if (dev == NULL) {
        return false;
    }

    ctrl_meas = (uint8_t)((dev->osrs_t << 5) | (dev->osrs_p << 2) | (uint8_t)BMP280_MODE_FORCED);
    if (!write_reg(dev, BMP280_REG_CTRL_MEAS, ctrl_meas)) {
        return false;
    }

    /* Table 13 (p. 18): worst-case measurement time is 43.2 ms at ultra-high resolution */
    for (uint8_t i = 0u; i < 60u; i++) {
        delay_ms_safe(dev, 2u);
        if (!bmp280_is_measuring(dev, &measuring)) {
            return false;
        }
        if (!measuring) {
            return true;
        }
    }
    return false;
}

static bool read_raw_all(const bmp280_t *dev, int32_t *out_adc_t, int32_t *out_adc_p, int32_t *out_adc_h) {
    uint8_t raw[8];
    size_t len = dev->has_humidity ? 8u : 6u;

    if (!read_regs(dev, BMP280_REG_PRESS_MSB, raw, len)) {
        return false;
    }

    *out_adc_p = (int32_t)(((uint32_t)raw[0] << 12) | ((uint32_t)raw[1] << 4) | ((uint32_t)raw[2] >> 4));
    *out_adc_t = (int32_t)(((uint32_t)raw[3] << 12) | ((uint32_t)raw[4] << 4) | ((uint32_t)raw[5] >> 4));
    if (out_adc_h != NULL) {
        *out_adc_h = dev->has_humidity ? (int32_t)(((uint32_t)raw[6] << 8) | (uint32_t)raw[7]) : 0;
    }
    return true;
}

bool bmp280_read_raw(const bmp280_t *dev, int32_t *out_adc_t, int32_t *out_adc_p) {
    if (dev == NULL || out_adc_t == NULL || out_adc_p == NULL) {
        return false;
    }
    return read_raw_all(dev, out_adc_t, out_adc_p, NULL);
}

static uint32_t compensate_humidity(const bmp280_t *dev, int32_t adc_h) {
    int32_t v;

    v = dev->t_fine - (int32_t)76800;
    v = (((((adc_h << 14) - (((int32_t)dev->calib.dig_H4) << 20) -
            (((int32_t)dev->calib.dig_H5) * v)) + (int32_t)16384) >> 15) *
         (((((((v * (int32_t)dev->calib.dig_H6) >> 10) *
              (((v * (int32_t)dev->calib.dig_H3) >> 11) + (int32_t)32768)) >> 10) +
            (int32_t)2097152) * (int32_t)dev->calib.dig_H2 + (int32_t)8192) >> 14));
    v = v - (((((v >> 15) * (v >> 15)) >> 7) * (int32_t)dev->calib.dig_H1) >> 4);
    if (v < 0) {
        v = 0;
    }
    if (v > 419430400) {
        v = 419430400;
    }
    return (uint32_t)(v >> 12);
}

/* Bosch BMP280.PDF Section 3.11.3 (p. 22): 32-bit T + 64-bit P compensation */
void bmp280_compensate(bmp280_t *dev, int32_t adc_t, int32_t adc_p, bmp280_reading_t *out) {
    int32_t var1_t, var2_t, t_x100;
    int64_t var1_p, var2_p, p;
    uint32_t p_q24_8;

    if (dev == NULL || out == NULL) {
        return;
    }

    var1_t = ((((adc_t >> 3) - ((int32_t)dev->calib.dig_T1 << 1))) * ((int32_t)dev->calib.dig_T2)) >> 11;
    var2_t = (((((adc_t >> 4) - ((int32_t)dev->calib.dig_T1)) *
                ((adc_t >> 4) - ((int32_t)dev->calib.dig_T1))) >> 12) *
              ((int32_t)dev->calib.dig_T3)) >> 14;
    dev->t_fine = var1_t + var2_t;
    t_x100 = (dev->t_fine * 5 + 128) >> 8;

    var1_p = ((int64_t)dev->t_fine) - 128000;
    var2_p = var1_p * var1_p * (int64_t)dev->calib.dig_P6;
    var2_p = var2_p + ((var1_p * (int64_t)dev->calib.dig_P5) * ((int64_t)1 << 17));
    var2_p = var2_p + (((int64_t)dev->calib.dig_P4) * ((int64_t)1 << 35));
    var1_p = ((var1_p * var1_p * (int64_t)dev->calib.dig_P3) >> 8) +
             ((var1_p * (int64_t)dev->calib.dig_P2) * ((int64_t)1 << 12));
    var1_p = (((((int64_t)1 << 47) + var1_p)) * ((int64_t)dev->calib.dig_P1)) >> 33;

    if (var1_p == 0) {
        p_q24_8 = 0u;
    } else {
        p = 1048576 - (int64_t)adc_p;
        p = (((p * ((int64_t)1 << 31)) - var2_p) * 3125) / var1_p;
        var1_p = (((int64_t)dev->calib.dig_P9) * (p >> 13) * (p >> 13)) >> 25;
        var2_p = (((int64_t)dev->calib.dig_P8) * p) >> 19;
        p = ((p + var1_p + var2_p) >> 8) + (((int64_t)dev->calib.dig_P7) * 16);
        p_q24_8 = (p > 0) ? (uint32_t)p : 0u;
    }

    out->temp_c_x100 = t_x100;
    out->pressure_pa_q24_8 = p_q24_8;
    out->humidity_q22_10 = 0u;
    out->temp_c = (float)t_x100 / 100.0f;
    out->pressure_pa = (float)p_q24_8 / 256.0f;
    out->pressure_hpa = out->pressure_pa / 100.0f;
    out->pressure_mmhg = out->pressure_pa * 0.0075006168f;
    out->humidity_pct = 0.0f;
}

bool bmp280_read(bmp280_t *dev, bmp280_reading_t *out) {
    int32_t adc_t = 0;
    int32_t adc_p = 0;
    int32_t adc_h = 0;

    if (dev == NULL || out == NULL) {
        return false;
    }
    if (dev->mode == (uint8_t)BMP280_MODE_SLEEP) {
        if (!bmp280_trigger_forced(dev)) {
            return false;
        }
    }
    if (!read_raw_all(dev, &adc_t, &adc_p, &adc_h)) {
        return false;
    }
    bmp280_compensate(dev, adc_t, adc_p, out);
    if (dev->has_humidity) {
        out->humidity_q22_10 = compensate_humidity(dev, adc_h);
        out->humidity_pct = (float)out->humidity_q22_10 / 1024.0f;
    }
    return true;
}
