/*
 * lcd1602.c - Portable C99 driver for LCD1602 over PCF8574/PCF8574A I2C backpack
 */
#include "lcd1602.h"

#define PCF_RS       0x01u
#define PCF_E        0x04u
#define PCF_BL       0x08u
#define CMD_CLEAR    0x01u
#define CMD_HOME     0x02u
#define CMD_ENTRY    0x06u
#define CMD_DISP_ON  0x0Cu
#define CMD_DISP_OFF 0x08u
#define CMD_FUNC_4B  0x28u
#define CMD_DDRAM    0x80u

static bool write_raw(lcd1602_t *dev, uint8_t b) {
    return dev->i2c.write(dev->i2c.ctx, dev->addr, &b, 1);
}

static bool write_nibble(lcd1602_t *dev, uint8_t nibble, bool is_data) {
    uint8_t data = (uint8_t)(((nibble & 0x0Fu) << 4) | dev->backlight_mask);
    if (is_data) data |= PCF_RS;
    if (!write_raw(dev, (uint8_t)(data | PCF_E))) return false;
    dev->time.delay_us(1);
    if (!write_raw(dev, (uint8_t)(data & ~PCF_E))) return false;
    dev->time.delay_us(40);
    return true;
}

static bool write_byte(lcd1602_t *dev, uint8_t val, bool is_data) {
    return write_nibble(dev, (uint8_t)(val >> 4), is_data) &&
           write_nibble(dev, (uint8_t)(val & 0x0Fu), is_data);
}

bool lcd1602_init(lcd1602_t *dev, hal_i2c_t i2c, hal_time_t time_if,
                  uint8_t addr, uint8_t cols, uint8_t rows, bool backlight) {
    dev->i2c = i2c;
    dev->time = time_if;
    dev->addr = addr;
    dev->cols = cols ? cols : 16;
    dev->rows = rows ? rows : 2;
    dev->backlight_mask = backlight ? PCF_BL : 0u;
    dev->display_ctrl = CMD_DISP_ON;

    if (!write_raw(dev, dev->backlight_mask)) return false;

    dev->time.delay_ms(50);
    if (!write_nibble(dev, 0x03, false)) return false;
    dev->time.delay_ms(5);
    if (!write_nibble(dev, 0x03, false)) return false;
    dev->time.delay_us(200);
    if (!write_nibble(dev, 0x03, false)) return false;
    dev->time.delay_us(200);
    if (!write_nibble(dev, 0x02, false)) return false;
    dev->time.delay_us(200);

    return lcd1602_command(dev, CMD_FUNC_4B) &&
           lcd1602_command(dev, CMD_DISP_OFF) &&
           lcd1602_clear(dev) &&
           lcd1602_command(dev, CMD_ENTRY) &&
           lcd1602_command(dev, dev->display_ctrl);
}

bool lcd1602_command(lcd1602_t *dev, uint8_t cmd) {
    if (!write_byte(dev, cmd, false)) return false;
    if (cmd == CMD_CLEAR || cmd == CMD_HOME) dev->time.delay_ms(2);
    return true;
}

bool lcd1602_clear(lcd1602_t *dev) { return lcd1602_command(dev, CMD_CLEAR); }
bool lcd1602_home(lcd1602_t *dev)  { return lcd1602_command(dev, CMD_HOME); }

bool lcd1602_set_backlight(lcd1602_t *dev, bool on) {
    dev->backlight_mask = on ? PCF_BL : 0u;
    return write_raw(dev, dev->backlight_mask);
}

bool lcd1602_move_to(lcd1602_t *dev, uint8_t col, uint8_t row) {
    static const uint8_t row_offsets[4] = {0x00, 0x40, 0x14, 0x54};
    if (row >= dev->rows) row = (uint8_t)(dev->rows - 1);
    if (col >= dev->cols) col = (uint8_t)(dev->cols - 1);
    return lcd1602_command(dev, (uint8_t)(CMD_DDRAM | (row_offsets[row & 3u] + col)));
}

bool lcd1602_putstr(lcd1602_t *dev, const char *str) {
    while (*str) {
        unsigned char c = (unsigned char)*str++;
        if (c < 0x20 || c > 0x7E) c = '?';
        if (!write_byte(dev, c, true)) return false;
    }
    return true;
}

bool lcd1602_write_line(lcd1602_t *dev, uint8_t row, const char *str) {
    if (!lcd1602_move_to(dev, 0, row)) return false;
    for (uint8_t i = 0; i < dev->cols; ++i) {
        unsigned char c = ' ';
        if (*str) {
            c = (unsigned char)*str++;
            if (c < 0x20 || c > 0x7E) c = '?';
        }
        if (!write_byte(dev, c, true)) return false;
    }
    return true;
}
