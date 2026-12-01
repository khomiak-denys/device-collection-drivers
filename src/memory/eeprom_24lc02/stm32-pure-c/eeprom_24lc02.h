/*
 * eeprom_24lc02.h - Portable C99 driver for Microchip 24LC02B I2C EEPROM
 * Specs: 2 Kbit (256 bytes), 8-byte page write buffer, 7-bit addr 0x50 (0xA0 >> 1),
 *        internal write cycle <= 5 ms.
 */
#ifndef EEPROM_24LC02_H
#define EEPROM_24LC02_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "hal_if.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EEPROM_24LC02_DEFAULT_ADDR  0x50u  /* 7-bit I2C address (0xA0 >> 1) */
#define EEPROM_24LC02_PAGE_SIZE     8u     /* 8 bytes per page */
#define EEPROM_24LC02_TOTAL_SIZE    256u   /* 2 Kbit = 256 bytes */
#define EEPROM_24LC02_WRITE_WAIT_MS 6u     /* Fallback wait if ACK polling unavailable */

#define EEPROM_24LC02_MEM_ADDR(page, offset) \
    ((uint16_t)(((uint16_t)(page) * EEPROM_24LC02_PAGE_SIZE) + (uint16_t)(offset)))

typedef struct {
    hal_i2c_t i2c;
    hal_time_t time;
    uint8_t addr;
} eeprom_24lc02_t;

void eeprom_24lc02_init(eeprom_24lc02_t *dev, hal_i2c_t i2c, hal_time_t time_if, uint8_t addr7);
bool eeprom_24lc02_is_ready(const eeprom_24lc02_t *dev);
bool eeprom_24lc02_wait_ready(const eeprom_24lc02_t *dev, uint32_t timeout_ms);

bool eeprom_24lc02_read(const eeprom_24lc02_t *dev, uint16_t mem_addr, uint8_t *data, size_t len);
bool eeprom_24lc02_write(const eeprom_24lc02_t *dev, uint16_t mem_addr, const uint8_t *data, size_t len);
/* Writes only pages/chunks whose contents actually changed (reduces EEPROM wear). */
bool eeprom_24lc02_update(const eeprom_24lc02_t *dev, uint16_t mem_addr, const uint8_t *data, size_t len);

bool eeprom_24lc02_read_byte(const eeprom_24lc02_t *dev, uint16_t mem_addr, uint8_t *out_byte);
bool eeprom_24lc02_write_byte(const eeprom_24lc02_t *dev, uint16_t mem_addr, uint8_t byte_val);

bool eeprom_24lc02_fill(const eeprom_24lc02_t *dev, uint16_t mem_addr, size_t len, uint8_t fill_byte);
bool eeprom_24lc02_erase_all(const eeprom_24lc02_t *dev);

#ifdef __cplusplus
}
#endif

#endif /* EEPROM_24LC02_H */
