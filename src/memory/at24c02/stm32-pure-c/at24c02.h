/*
 * at24c02.h - Portable C99 driver for AT24C02 / AT24C02C I2C EEPROM
 * Specs: 2 Kbit (256 bytes), 8-byte page write buffer, 7-bit addr 0x50..0x57 (A2/A1/A0),
 *        write cycle tWR <= 5 ms (10 ms legacy fallback), optional hardware WP pin.
 */
#ifndef AT24C02_H
#define AT24C02_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "hal_if.h"

#ifdef __cplusplus
extern "C" {
#endif

#define AT24C02_BASE_ADDR     0x50u
#define AT24C02_PAGE_SIZE     8u
#define AT24C02_TOTAL_SIZE    256u
#define AT24C02_WRITE_WAIT_MS 10u

/* Build 7-bit I2C address from hardware pins A2, A1, A0 (each 0 or 1) -> 0x50..0x57 */
#define AT24C02_ADDR(a2, a1, a0) \
    ((uint8_t)(AT24C02_BASE_ADDR | (((a2) & 1u) << 2) | (((a1) & 1u) << 1) | ((a0) & 1u)))

#define AT24C02_MEM_ADDR(page, offset) \
    ((uint16_t)(((uint16_t)(page) * AT24C02_PAGE_SIZE) + (uint16_t)(offset)))

typedef struct {
    hal_i2c_t i2c;
    hal_time_t time;
    hal_gpio_t wp;
    bool has_wp;
    uint8_t addr;
} at24c02_t;

/* Pass wp_opt = NULL if WP (pin 7) is tied directly to GND. */
void at24c02_init(at24c02_t *dev, hal_i2c_t i2c, hal_time_t time_if,
                  uint8_t addr7, const hal_gpio_t *wp_opt);
void at24c02_set_write_protect(const at24c02_t *dev, bool enabled);

bool at24c02_is_ready(const at24c02_t *dev);
bool at24c02_wait_ready(const at24c02_t *dev, uint32_t timeout_ms);

bool at24c02_read(const at24c02_t *dev, uint16_t mem_addr, uint8_t *data, size_t len);
bool at24c02_write(const at24c02_t *dev, uint16_t mem_addr, const uint8_t *data, size_t len);
bool at24c02_write_verify(const at24c02_t *dev, uint16_t mem_addr, const uint8_t *data, size_t len);
bool at24c02_update(const at24c02_t *dev, uint16_t mem_addr, const uint8_t *data, size_t len);

bool at24c02_read_byte(const at24c02_t *dev, uint16_t mem_addr, uint8_t *out_byte);
bool at24c02_write_byte(const at24c02_t *dev, uint16_t mem_addr, uint8_t byte_val);

bool at24c02_fill(const at24c02_t *dev, uint16_t mem_addr, size_t len, uint8_t fill_byte);
bool at24c02_erase_all(const at24c02_t *dev);

#ifdef __cplusplus
}
#endif

#endif /* AT24C02_H */
