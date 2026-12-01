/*
 * lcd1602.h - Portable C99 driver for LCD1602 over PCF8574/PCF8574A I2C backpack
 */
#ifndef LCD1602_H
#define LCD1602_H

#include <stdbool.h>
#include <stdint.h>
#include "hal_if.h"

#ifdef __cplusplus
extern "C" {
#endif

#define LCD1602_DEFAULT_ADDR 0x27

typedef struct {
    hal_i2c_t i2c;
    hal_time_t time;
    uint8_t addr;
    uint8_t cols;
    uint8_t rows;
    uint8_t backlight_mask;
    uint8_t display_ctrl;
} lcd1602_t;

bool lcd1602_init(lcd1602_t *dev, hal_i2c_t i2c, hal_time_t time_if,
                  uint8_t addr, uint8_t cols, uint8_t rows, bool backlight);
bool lcd1602_command(lcd1602_t *dev, uint8_t cmd);
bool lcd1602_clear(lcd1602_t *dev);
bool lcd1602_home(lcd1602_t *dev);
bool lcd1602_set_backlight(lcd1602_t *dev, bool on);
bool lcd1602_move_to(lcd1602_t *dev, uint8_t col, uint8_t row);
bool lcd1602_putstr(lcd1602_t *dev, const char *str);
bool lcd1602_write_line(lcd1602_t *dev, uint8_t row, const char *str);

#ifdef __cplusplus
}
#endif

#endif /* LCD1602_H */

