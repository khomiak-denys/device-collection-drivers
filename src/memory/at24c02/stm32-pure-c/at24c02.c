/*
 * at24c02.c - Portable C99 driver for AT24C02 / AT24C02C I2C EEPROM
 * Supports A2/A1/A0 addressing (0x50..0x57), optional WP pin control,
 * automatic 8-byte page splitting, ACK polling, write verification, and I2C recovery.
 */
#include "at24c02.h"
#include <string.h>

void at24c02_init(at24c02_t *dev, hal_i2c_t i2c, hal_time_t time_if,
                  uint8_t addr7, const hal_gpio_t *wp_opt) {
    dev->i2c = i2c;
    dev->time = time_if;
    dev->addr = (addr7 >= 0x50u && addr7 <= 0x57u) ? addr7 : AT24C02_BASE_ADDR;

    if (wp_opt && wp_opt->write) {
        dev->wp = *wp_opt;
        dev->has_wp = true;
        dev->wp.write(dev->wp.ctx, true); /* Protect by default when idle */
    } else {
        dev->wp.ctx = NULL;
        dev->wp.write = NULL;
        dev->wp.read = NULL;
        dev->has_wp = false;
    }
}

void at24c02_set_write_protect(const at24c02_t *dev, bool enabled) {
    if (dev && dev->has_wp) {
        dev->wp.write(dev->wp.ctx, enabled);
    }
}

bool at24c02_is_ready(const at24c02_t *dev) {
    if (!dev || !dev->i2c.is_ready) {
        return true;
    }
    return dev->i2c.is_ready(dev->i2c.ctx, dev->addr);
}

bool at24c02_wait_ready(const at24c02_t *dev, uint32_t timeout_ms) {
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
        dev->time.delay_ms(AT24C02_WRITE_WAIT_MS);
    }
    return true;
}

bool at24c02_read(const at24c02_t *dev, uint16_t mem_addr, uint8_t *data, size_t len) {
    if (!dev || !data || len == 0 || !dev->i2c.mem_read) {
        return false;
    }
    if ((size_t)mem_addr + len > AT24C02_TOTAL_SIZE) {
        return false;
    }

    if (dev->i2c.mem_read(dev->i2c.ctx, dev->addr, (uint8_t)mem_addr, data, len)) {
        return true;
    }
    if (dev->i2c.recover) {
        dev->i2c.recover(dev->i2c.ctx);
        return dev->i2c.mem_read(dev->i2c.ctx, dev->addr, (uint8_t)mem_addr, data, len);
    }
    return false;
}

static bool write_page_chunk(const at24c02_t *dev, uint8_t page_addr,
                             const uint8_t *chunk, size_t chunk_len) {
    uint8_t frame[1 + AT24C02_PAGE_SIZE];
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
    return at24c02_wait_ready(dev, 20u);
}

bool at24c02_write(const at24c02_t *dev, uint16_t mem_addr, const uint8_t *data, size_t len) {
    if (!dev || !data || len == 0 || !dev->i2c.write) {
        return false;
    }
    if ((size_t)mem_addr + len > AT24C02_TOTAL_SIZE) {
        return false;
    }

    at24c02_set_write_protect(dev, false);

    bool ok = true;
    size_t offset = 0;
    while (offset < len) {
        uint16_t cur_addr = (uint16_t)(mem_addr + offset);
        size_t page_space = AT24C02_PAGE_SIZE - (cur_addr % AT24C02_PAGE_SIZE);
        size_t chunk_len = len - offset;
        if (chunk_len > page_space) {
            chunk_len = page_space;
        }

        if (!write_page_chunk(dev, (uint8_t)cur_addr, data + offset, chunk_len)) {
            ok = false;
            break;
        }
        offset += chunk_len;
    }

    at24c02_set_write_protect(dev, true);
    return ok;
}

bool at24c02_write_verify(const at24c02_t *dev, uint16_t mem_addr, const uint8_t *data, size_t len) {
    if (!at24c02_write(dev, mem_addr, data, len)) {
        return false;
    }

    uint8_t check[AT24C02_PAGE_SIZE];
    size_t offset = 0;
    while (offset < len) {
        size_t chunk_len = len - offset;
        if (chunk_len > AT24C02_PAGE_SIZE) {
            chunk_len = AT24C02_PAGE_SIZE;
        }
        if (!at24c02_read(dev, (uint16_t)(mem_addr + offset), check, chunk_len)) {
            return false;
        }
        if (memcmp(check, data + offset, chunk_len) != 0) {
            return false;
        }
        offset += chunk_len;
    }
    return true;
}

bool at24c02_update(const at24c02_t *dev, uint16_t mem_addr, const uint8_t *data, size_t len) {
    if (!dev || !data || len == 0 || (size_t)mem_addr + len > AT24C02_TOTAL_SIZE) {
        return false;
    }

    uint8_t existing[AT24C02_PAGE_SIZE];
    size_t offset = 0;
    while (offset < len) {
        uint16_t cur_addr = (uint16_t)(mem_addr + offset);
        size_t page_space = AT24C02_PAGE_SIZE - (cur_addr % AT24C02_PAGE_SIZE);
        size_t chunk_len = len - offset;
        if (chunk_len > page_space) {
            chunk_len = page_space;
        }

        if (!at24c02_read(dev, cur_addr, existing, chunk_len)) {
            return false;
        }
        if (memcmp(existing, data + offset, chunk_len) != 0) {
            at24c02_set_write_protect(dev, false);
            bool ok = write_page_chunk(dev, (uint8_t)cur_addr, data + offset, chunk_len);
            at24c02_set_write_protect(dev, true);
            if (!ok) {
                return false;
            }
        }
        offset += chunk_len;
    }
    return true;
}

bool at24c02_read_byte(const at24c02_t *dev, uint16_t mem_addr, uint8_t *out_byte) {
    return at24c02_read(dev, mem_addr, out_byte, 1u);
}

bool at24c02_write_byte(const at24c02_t *dev, uint16_t mem_addr, uint8_t byte_val) {
    return at24c02_write(dev, mem_addr, &byte_val, 1u);
}

bool at24c02_fill(const at24c02_t *dev, uint16_t mem_addr, size_t len, uint8_t fill_byte) {
    if (!dev || len == 0 || (size_t)mem_addr + len > AT24C02_TOTAL_SIZE) {
        return false;
    }

    uint8_t page[AT24C02_PAGE_SIZE];
    memset(page, fill_byte, sizeof(page));

    at24c02_set_write_protect(dev, false);
    bool ok = true;
    size_t offset = 0;
    while (offset < len) {
        uint16_t cur_addr = (uint16_t)(mem_addr + offset);
        size_t page_space = AT24C02_PAGE_SIZE - (cur_addr % AT24C02_PAGE_SIZE);
        size_t chunk_len = len - offset;
        if (chunk_len > page_space) {
            chunk_len = page_space;
        }
        if (!write_page_chunk(dev, (uint8_t)cur_addr, page, chunk_len)) {
            ok = false;
            break;
        }
        offset += chunk_len;
    }
    at24c02_set_write_protect(dev, true);
    return ok;
}

bool at24c02_erase_all(const at24c02_t *dev) {
    return at24c02_fill(dev, 0u, AT24C02_TOTAL_SIZE, 0xFFu);
}
