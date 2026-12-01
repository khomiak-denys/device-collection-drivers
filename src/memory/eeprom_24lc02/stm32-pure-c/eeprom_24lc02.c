/*
 * eeprom_24lc02.c - Portable C99 driver for Microchip 24LC02B I2C EEPROM
 * Supports automatic 8-byte page-boundary splitting, ACK polling, and I2C retry/recovery.
 */
#include "eeprom_24lc02.h"
#include <string.h>

void eeprom_24lc02_init(eeprom_24lc02_t *dev, hal_i2c_t i2c, hal_time_t time_if, uint8_t addr7) {
    dev->i2c = i2c;
    dev->time = time_if;
    dev->addr = addr7 ? addr7 : EEPROM_24LC02_DEFAULT_ADDR;
}

bool eeprom_24lc02_is_ready(const eeprom_24lc02_t *dev) {
    if (!dev || !dev->i2c.is_ready) {
        return true;
    }
    return dev->i2c.is_ready(dev->i2c.ctx, dev->addr);
}

bool eeprom_24lc02_wait_ready(const eeprom_24lc02_t *dev, uint32_t timeout_ms) {
    if (!dev) {
        return false;
    }
    if (dev->i2c.is_ready && dev->time.ticks_ms) {
        uint32_t start = dev->time.ticks_ms();
        while ((dev->time.ticks_ms() - start) < timeout_ms) {
            if (dev->i2c.is_ready(dev->i2c.ctx, dev->addr)) {
                return true;
            }
            if (dev->time.delay_ms) {
                dev->time.delay_ms(1);
            }
        }
        return dev->i2c.is_ready(dev->i2c.ctx, dev->addr);
    }

    if (dev->time.delay_ms) {
        dev->time.delay_ms(EEPROM_24LC02_WRITE_WAIT_MS);
    }
    return true;
}

bool eeprom_24lc02_read(const eeprom_24lc02_t *dev, uint16_t mem_addr, uint8_t *data, size_t len) {
    if (!dev || !data || len == 0 || !dev->i2c.mem_read) {
        return false;
    }
    if ((size_t)mem_addr + len > EEPROM_24LC02_TOTAL_SIZE) {
        return false;
    }

    if (dev->i2c.mem_read(dev->i2c.ctx, dev->addr, (uint8_t)mem_addr, data, len)) {
        return true;
    }

    /* One retry after bus recovery if the port supports it */
    if (dev->i2c.recover) {
        dev->i2c.recover(dev->i2c.ctx);
        return dev->i2c.mem_read(dev->i2c.ctx, dev->addr, (uint8_t)mem_addr, data, len);
    }
    return false;
}

static bool write_page_chunk(const eeprom_24lc02_t *dev, uint8_t page_addr,
                             const uint8_t *chunk, size_t chunk_len) {
    uint8_t frame[1 + EEPROM_24LC02_PAGE_SIZE];
    frame[0] = page_addr;
    memcpy(&frame[1], chunk, chunk_len);

    bool ok = dev->i2c.write(dev->i2c.ctx, dev->addr, frame, 1u + chunk_len);
    if (!ok && dev->i2c.recover) {
        dev->i2c.recover(dev->i2c.ctx);
        ok = dev->i2c.write(dev->i2c.ctx, dev->addr, frame, 1u + chunk_len);
    }
    if (!ok) {
        return false;
    }
    return eeprom_24lc02_wait_ready(dev, 20u);
}

bool eeprom_24lc02_write(const eeprom_24lc02_t *dev, uint16_t mem_addr, const uint8_t *data, size_t len) {
    if (!dev || !data || len == 0 || !dev->i2c.write) {
        return false;
    }
    if ((size_t)mem_addr + len > EEPROM_24LC02_TOTAL_SIZE) {
        return false;
    }

    size_t offset = 0;
    while (offset < len) {
        uint16_t cur_addr = (uint16_t)(mem_addr + offset);
        size_t page_space = EEPROM_24LC02_PAGE_SIZE - (cur_addr % EEPROM_24LC02_PAGE_SIZE);
        size_t chunk_len = len - offset;
        if (chunk_len > page_space) {
            chunk_len = page_space;
        }

        if (!write_page_chunk(dev, (uint8_t)cur_addr, data + offset, chunk_len)) {
            return false;
        }
        offset += chunk_len;
    }
    return true;
}

bool eeprom_24lc02_update(const eeprom_24lc02_t *dev, uint16_t mem_addr, const uint8_t *data, size_t len) {
    if (!dev || !data || len == 0) {
        return false;
    }
    if ((size_t)mem_addr + len > EEPROM_24LC02_TOTAL_SIZE) {
        return false;
    }

    uint8_t existing[EEPROM_24LC02_PAGE_SIZE];
    size_t offset = 0;
    while (offset < len) {
        uint16_t cur_addr = (uint16_t)(mem_addr + offset);
        size_t page_space = EEPROM_24LC02_PAGE_SIZE - (cur_addr % EEPROM_24LC02_PAGE_SIZE);
        size_t chunk_len = len - offset;
        if (chunk_len > page_space) {
            chunk_len = page_space;
        }

        if (!eeprom_24lc02_read(dev, cur_addr, existing, chunk_len)) {
            return false;
        }
        if (memcmp(existing, data + offset, chunk_len) != 0) {
            if (!write_page_chunk(dev, (uint8_t)cur_addr, data + offset, chunk_len)) {
                return false;
            }
        }
        offset += chunk_len;
    }
    return true;
}

bool eeprom_24lc02_read_byte(const eeprom_24lc02_t *dev, uint16_t mem_addr, uint8_t *out_byte) {
    return eeprom_24lc02_read(dev, mem_addr, out_byte, 1u);
}

bool eeprom_24lc02_write_byte(const eeprom_24lc02_t *dev, uint16_t mem_addr, uint8_t byte_val) {
    return eeprom_24lc02_write(dev, mem_addr, &byte_val, 1u);
}

bool eeprom_24lc02_fill(const eeprom_24lc02_t *dev, uint16_t mem_addr, size_t len, uint8_t fill_byte) {
    if (!dev || len == 0 || (size_t)mem_addr + len > EEPROM_24LC02_TOTAL_SIZE) {
        return false;
    }
    uint8_t page[EEPROM_24LC02_PAGE_SIZE];
    memset(page, fill_byte, sizeof(page));

    size_t offset = 0;
    while (offset < len) {
        uint16_t cur_addr = (uint16_t)(mem_addr + offset);
        size_t page_space = EEPROM_24LC02_PAGE_SIZE - (cur_addr % EEPROM_24LC02_PAGE_SIZE);
        size_t chunk_len = len - offset;
        if (chunk_len > page_space) {
            chunk_len = page_space;
        }
        if (!write_page_chunk(dev, (uint8_t)cur_addr, page, chunk_len)) {
            return false;
        }
        offset += chunk_len;
    }
    return true;
}

bool eeprom_24lc02_erase_all(const eeprom_24lc02_t *dev) {
    return eeprom_24lc02_fill(dev, 0u, EEPROM_24LC02_TOTAL_SIZE, 0xFFu);
}
