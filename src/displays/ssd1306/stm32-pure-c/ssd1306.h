/*
 * ssd1306.h - Portable C99 driver for SSD1306 128x64 OLED display (I2C)
 */
#ifndef SSD1306_H
#define SSD1306_H

#include <stdbool.h>
#include <stdint.h>
#include "hal_if.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SSD1306_WIDTH        128
#define SSD1306_HEIGHT       64
#define SSD1306_PAGES        (SSD1306_HEIGHT / 8)
#define SSD1306_BUF_SIZE     (SSD1306_WIDTH * SSD1306_PAGES)
#define SSD1306_DEFAULT_ADDR 0x3C

typedef struct {
    hal_i2c_t i2c;
    uint8_t addr;
    bool external_vcc;
    uint8_t tx_buf[1 + SSD1306_BUF_SIZE];
} ssd1306_t;

bool ssd1306_init(ssd1306_t *dev, hal_i2c_t i2c, uint8_t addr, bool external_vcc);
bool ssd1306_power(ssd1306_t *dev, bool on);
bool ssd1306_contrast(ssd1306_t *dev, uint8_t contrast);
bool ssd1306_invert(ssd1306_t *dev, bool invert);
bool ssd1306_show(ssd1306_t *dev);

void ssd1306_fill(ssd1306_t *dev, uint8_t color);
void ssd1306_pixel(ssd1306_t *dev, int x, int y, uint8_t color);
void ssd1306_hline(ssd1306_t *dev, int x, int y, int w, uint8_t color);
void ssd1306_vline(ssd1306_t *dev, int x, int y, int h, uint8_t color);
void ssd1306_line(ssd1306_t *dev, int x0, int y0, int x1, int y1, uint8_t color);
void ssd1306_rect(ssd1306_t *dev, int x, int y, int w, int h, uint8_t color);
void ssd1306_fill_rect(ssd1306_t *dev, int x, int y, int w, int h, uint8_t color);
void ssd1306_text(ssd1306_t *dev, int x, int y, const char *str, uint8_t color);
void ssd1306_text_scaled(ssd1306_t *dev, int x, int y, const char *str, int scale, uint8_t color);

#ifdef __cplusplus
}
#endif

#endif /* SSD1306_H */
