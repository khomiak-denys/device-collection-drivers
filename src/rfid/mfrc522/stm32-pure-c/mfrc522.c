/*
 * mfrc522.c - Portable C99 driver for NXP MFRC522 (RC522) 13.56 MHz RFID/NFC reader
 *
 * Reference: RC522.PDF (NXP MFRC522 Rev. 3.4)
 *   - SPI read/write framing: Section 8.1.2, Tables 6-8 (pp. 9-10)
 *   - Timer 25 us prescaler example: Section 8.5 (p. 30)
 *   - Reset & oscillator startup: Section 8.8 (p. 32)
 *   - Registers & commands: Sections 9-10 (pp. 33-70)
 */
#include "mfrc522.h"

#define BIT_POWER_DOWN  0x10u /* CommandReg bit 4 */
#define BIT_FLUSH_BUF   0x80u /* FIFOLevelReg bit 7 */
#define BIT_START_SEND  0x80u /* BitFramingReg bit 7 */
#define BIT_CRC_IRQ     0x04u /* DivIrqReg bit 2 */
#define BIT_TX_IRQ      0x40u /* ComIrqReg bit 6 */
#define BIT_RX_IRQ      0x20u /* ComIrqReg bit 5 */
#define BIT_IDLE_IRQ    0x10u /* ComIrqReg bit 4 */
#define BIT_ERR_IRQ     0x02u /* ComIrqReg bit 1 */
#define BIT_TIMER_IRQ   0x01u /* ComIrqReg bit 0 */
#define BIT_CRYPTO1_ON  0x08u /* Status2Reg bit 3 */

#define ERR_PROTOCOL    0x01u
#define ERR_PARITY      0x02u
#define ERR_CRC         0x04u
#define ERR_COLL        0x08u
#define ERR_BUF_OVFL    0x10u

static void delay_ms_safe(const mfrc522_t *dev, uint32_t ms) {
    if (dev->time.delay_ms != NULL) {
        dev->time.delay_ms(ms);
    } else if (dev->time.delay_us != NULL) {
        dev->time.delay_us(ms * 1000u);
    }
}

static void delay_us_safe(const mfrc522_t *dev, uint32_t us) {
    if (dev->time.delay_us != NULL) {
        dev->time.delay_us(us);
    } else if (dev->time.delay_ms != NULL && us >= 1000u) {
        dev->time.delay_ms(us / 1000u);
    }
}

static void cs_select(const mfrc522_t *dev, bool active) {
    if (dev->cs.write != NULL) {
        dev->cs.write(dev->cs.ctx, !active); /* NSS is active LOW */
    }
}

static bool timeout_expired(const mfrc522_t *dev, uint32_t start_ms, uint32_t limit_ms, uint32_t *iters) {
    if (dev->time.ticks_ms != NULL) {
        return (uint32_t)(dev->time.ticks_ms() - start_ms) >= limit_ms;
    }
    delay_us_safe(dev, 100u);
    (*iters)++;
    return (*iters) >= (limit_ms * 10u);
}

bool mfrc522_read_reg(const mfrc522_t *dev, uint8_t reg, uint8_t *out_val) {
    uint8_t tx[2];
    uint8_t rx[2];
    bool ok;

    if (dev == NULL || out_val == NULL) {
        return false;
    }

    if (dev->use_i2c) {
        if (dev->i2c.mem_read == NULL) {
            return false;
        }
        /* RC522.PDF Section 8.1.4.7, Fig. 17: unshifted 6-bit register address */
        return dev->i2c.mem_read(dev->i2c.ctx, dev->i2c_addr,
                                 (uint8_t)(reg & 0x3Fu), out_val, 1u);
    }

    if (dev->spi.transfer == NULL) {
        return false;
    }

    tx[0] = (uint8_t)(((reg << 1) & 0x7Eu) | 0x80u); /* Table 8: MSB=1 read, LSB=0 */
    tx[1] = 0x00u;                                    /* Table 6: last MOSI byte = 0x00 */

    cs_select(dev, true);
    ok = dev->spi.transfer(dev->spi.ctx, tx, rx, 2u);
    cs_select(dev, false);

    if (ok) {
        *out_val = rx[1];
    }
    return ok;
}

bool mfrc522_write_reg(const mfrc522_t *dev, uint8_t reg, uint8_t val) {
    uint8_t tx[2];
    bool ok;

    if (dev == NULL) {
        return false;
    }

    if (dev->use_i2c) {
        if (dev->i2c.write == NULL) {
            return false;
        }
        /* RC522.PDF Section 8.1.4.6, Fig. 17: [reg & 0x3F, data] */
        tx[0] = (uint8_t)(reg & 0x3Fu);
        tx[1] = val;
        return dev->i2c.write(dev->i2c.ctx, dev->i2c_addr, tx, 2u);
    }

    if (dev->spi.transfer == NULL) {
        return false;
    }

    tx[0] = (uint8_t)((reg << 1) & 0x7Eu); /* Table 8: MSB=0 write, LSB=0 */
    tx[1] = val;

    cs_select(dev, true);
    ok = dev->spi.transfer(dev->spi.ctx, tx, NULL, 2u);
    cs_select(dev, false);
    return ok;
}

bool mfrc522_read_reg_buf(const mfrc522_t *dev, uint8_t reg, uint8_t *buf, size_t len) {
    uint8_t tx[MFRC522_FIFO_SIZE + 1u];
    uint8_t rx[MFRC522_FIFO_SIZE + 1u];
    uint8_t addr_byte;
    bool ok;

    if (dev == NULL || buf == NULL || len > MFRC522_FIFO_SIZE) {
        return false;
    }
    if (len == 0u) {
        return true;
    }

    if (dev->use_i2c) {
        if (dev->i2c.mem_read == NULL) {
            return false;
        }
        return dev->i2c.mem_read(dev->i2c.ctx, dev->i2c_addr,
                                 (uint8_t)(reg & 0x3Fu), buf, len);
    }

    if (dev->spi.transfer == NULL) {
        return false;
    }

    addr_byte = (uint8_t)(((reg << 1) & 0x7Eu) | 0x80u);
    for (size_t i = 0u; i < len; i++) {
        tx[i] = addr_byte;
    }
    tx[len] = 0x00u; /* Table 6: final MOSI byte must be 0x00 */

    cs_select(dev, true);
    ok = dev->spi.transfer(dev->spi.ctx, tx, rx, len + 1u);
    cs_select(dev, false);

    if (ok) {
        for (size_t i = 0u; i < len; i++) {
            buf[i] = rx[i + 1u];
        }
    }
    return ok;
}

bool mfrc522_write_reg_buf(const mfrc522_t *dev, uint8_t reg, const uint8_t *buf, size_t len) {
    uint8_t tx[MFRC522_FIFO_SIZE + 1u];
    bool ok;

    if (dev == NULL || buf == NULL || len > MFRC522_FIFO_SIZE) {
        return false;
    }
    if (len == 0u) {
        return true;
    }

    if (dev->use_i2c) {
        if (dev->i2c.write == NULL) {
            return false;
        }
        tx[0] = (uint8_t)(reg & 0x3Fu);
        for (size_t i = 0u; i < len; i++) {
            tx[i + 1u] = buf[i];
        }
        return dev->i2c.write(dev->i2c.ctx, dev->i2c_addr, tx, len + 1u);
    }

    if (dev->spi.transfer == NULL) {
        return false;
    }

    tx[0] = (uint8_t)((reg << 1) & 0x7Eu);
    for (size_t i = 0u; i < len; i++) {
        tx[i + 1u] = buf[i];
    }

    cs_select(dev, true);
    ok = dev->spi.transfer(dev->spi.ctx, tx, NULL, len + 1u);
    cs_select(dev, false);
    return ok;
}

bool mfrc522_set_bitmask(const mfrc522_t *dev, uint8_t reg, uint8_t mask) {
    uint8_t tmp = 0u;
    if (!mfrc522_read_reg(dev, reg, &tmp)) {
        return false;
    }
    return mfrc522_write_reg(dev, reg, (uint8_t)(tmp | mask));
}

bool mfrc522_clear_bitmask(const mfrc522_t *dev, uint8_t reg, uint8_t mask) {
    uint8_t tmp = 0u;
    if (!mfrc522_read_reg(dev, reg, &tmp)) {
        return false;
    }
    return mfrc522_write_reg(dev, reg, (uint8_t)(tmp & (uint8_t)(~mask)));
}

bool mfrc522_soft_reset(const mfrc522_t *dev) {
    uint8_t cmd = 0u;
    uint32_t start_ms;
    uint32_t iters = 0u;

    if (dev == NULL || !mfrc522_write_reg(dev, MFRC522_REG_COMMAND, MFRC522_CMD_SOFT_RESET)) {
        return false;
    }

    start_ms = (dev->time.ticks_ms != NULL) ? dev->time.ticks_ms() : 0u;
    /* Wait for PowerDown bit to clear (crystal oscillator stable + 37.74 us, Section 8.8.2) */
    for (;;) {
        delay_ms_safe(dev, 1u);
        if (!mfrc522_read_reg(dev, MFRC522_REG_COMMAND, &cmd)) {
            return false;
        }
        if ((cmd & BIT_POWER_DOWN) == 0u) {
            break;
        }
        if (timeout_expired(dev, start_ms, 50u, &iters)) {
            return false;
        }
    }
    return true;
}

bool mfrc522_get_version(const mfrc522_t *dev, uint8_t *out_version) {
    return mfrc522_read_reg(dev, MFRC522_REG_VERSION, out_version);
}

bool mfrc522_antenna_on(const mfrc522_t *dev) {
    uint8_t val = 0u;
    if (!mfrc522_read_reg(dev, MFRC522_REG_TX_CONTROL, &val)) {
        return false;
    }
    if ((val & 0x03u) != 0x03u) {
        return mfrc522_write_reg(dev, MFRC522_REG_TX_CONTROL, (uint8_t)(val | 0x03u));
    }
    return true;
}

bool mfrc522_antenna_off(const mfrc522_t *dev) {
    return mfrc522_clear_bitmask(dev, MFRC522_REG_TX_CONTROL, 0x03u);
}

bool mfrc522_set_antenna_gain(const mfrc522_t *dev, uint8_t gain) {
    if (gain > 7u) {
        return false;
    }
    return mfrc522_write_reg(dev, MFRC522_REG_RF_CFG, (uint8_t)(gain << 4));
}

bool mfrc522_get_antenna_gain(const mfrc522_t *dev, uint8_t *out_gain) {
    uint8_t val = 0u;
    if (out_gain == NULL || !mfrc522_read_reg(dev, MFRC522_REG_RF_CFG, &val)) {
        return false;
    }
    *out_gain = (uint8_t)((val >> 4) & 0x07u);
    return true;
}

bool mfrc522_power_down(const mfrc522_t *dev, bool hard) {
    if (dev == NULL) {
        return false;
    }
    if (hard && dev->has_rst && dev->rst.write != NULL) {
        dev->rst.write(dev->rst.ctx, false);
        return true;
    }
    return mfrc522_set_bitmask(dev, MFRC522_REG_COMMAND, BIT_POWER_DOWN);
}

bool mfrc522_wake_up(const mfrc522_t *dev) {
    uint8_t cmd = 0u;
    uint32_t start_ms;
    uint32_t iters = 0u;

    if (dev == NULL) {
        return false;
    }
    if (dev->has_rst && dev->rst.read != NULL && !dev->rst.read(dev->rst.ctx)) {
        if (dev->rst.write != NULL) {
            dev->rst.write(dev->rst.ctx, true);
            delay_ms_safe(dev, 50u);
        }
    }
    if (!mfrc522_clear_bitmask(dev, MFRC522_REG_COMMAND, BIT_POWER_DOWN)) {
        return false;
    }

    start_ms = (dev->time.ticks_ms != NULL) ? dev->time.ticks_ms() : 0u;
    for (;;) {
        if (!mfrc522_read_reg(dev, MFRC522_REG_COMMAND, &cmd)) {
            return false;
        }
        if ((cmd & BIT_POWER_DOWN) == 0u) {
            return true;
        }
        if (timeout_expired(dev, start_ms, 50u, &iters)) {
            return false;
        }
    }
}

static void assign_rst_pin(mfrc522_t *dev, const hal_gpio_t *rst_opt) {
    dev->has_rst = (rst_opt != NULL && rst_opt->write != NULL);
    if (dev->has_rst) {
        dev->rst = *rst_opt;
    } else {
        dev->rst.ctx = NULL;
        dev->rst.write = NULL;
        dev->rst.read = NULL;
    }
}

static bool mfrc522_reset_and_configure(mfrc522_t *dev) {
    if (dev->has_rst) {
        /* Section 8.8.1: NRSTPD must be LOW >= 100 ns; use 2 ms then wait 50 ms for crystal */
        dev->rst.write(dev->rst.ctx, false);
        delay_ms_safe(dev, 2u);
        dev->rst.write(dev->rst.ctx, true);
        delay_ms_safe(dev, 50u);
    } else {
        if (!mfrc522_soft_reset(dev)) {
            return false;
        }
    }

    /* Reset baud rates & ModWidth to ISO/IEC 14443-A 106 kBd defaults */
    if (!mfrc522_write_reg(dev, MFRC522_REG_TX_MODE, 0x00u) ||
        !mfrc522_write_reg(dev, MFRC522_REG_RX_MODE, 0x00u) ||
        !mfrc522_write_reg(dev, MFRC522_REG_MOD_WIDTH, 0x26u)) {
        return false;
    }

    /* Section 8.5 (p. 30): TAuto=1, TPrescaler=169 (0x0A9) -> 25 us tick; reload 1000 -> 25 ms */
    if (!mfrc522_write_reg(dev, MFRC522_REG_T_MODE, 0x80u) ||
        !mfrc522_write_reg(dev, MFRC522_REG_T_PRESCALER, 0xA9u) ||
        !mfrc522_write_reg(dev, MFRC522_REG_T_RELOAD_H, 0x03u) ||
        !mfrc522_write_reg(dev, MFRC522_REG_T_RELOAD_L, 0xE8u)) {
        return false;
    }

    /* Force 100% ASK modulation for ISO/IEC 14443-A; CRC preset 0x6363, TxWaitRF=1 */
    if (!mfrc522_write_reg(dev, MFRC522_REG_TX_ASK, 0x40u) ||
        !mfrc522_write_reg(dev, MFRC522_REG_MODE, 0x3Du)) {
        return false;
    }

    return mfrc522_antenna_on(dev);
}

bool mfrc522_init(mfrc522_t *dev, hal_spi_t spi, hal_gpio_t cs,
                  const hal_gpio_t *rst_opt, hal_time_t time_if) {
    if (dev == NULL || spi.transfer == NULL || cs.write == NULL) {
        return false;
    }

    dev->use_i2c = false;
    dev->spi = spi;
    dev->cs = cs;
    dev->i2c.ctx = NULL;
    dev->i2c.write = NULL;
    dev->i2c.mem_read = NULL;
    dev->i2c.is_ready = NULL;
    dev->i2c.recover = NULL;
    dev->i2c_addr = 0u;
    dev->time = time_if;
    assign_rst_pin(dev, rst_opt);

    cs_select(dev, false);
    return mfrc522_reset_and_configure(dev);
}

bool mfrc522_init_i2c(mfrc522_t *dev, hal_i2c_t i2c, uint8_t addr7,
                      const hal_gpio_t *rst_opt, hal_time_t time_if) {
    if (dev == NULL || i2c.write == NULL || i2c.mem_read == NULL) {
        return false;
    }

    dev->use_i2c = true;
    dev->spi.ctx = NULL;
    dev->spi.transfer = NULL;
    dev->cs.ctx = NULL;
    dev->cs.write = NULL;
    dev->cs.read = NULL;
    dev->i2c = i2c;
    dev->i2c_addr = addr7 ? addr7 : MFRC522_DEFAULT_I2C_ADDR;
    dev->time = time_if;
    assign_rst_pin(dev, rst_opt);

    return mfrc522_reset_and_configure(dev);
}

mfrc522_status_t mfrc522_calc_crc(const mfrc522_t *dev, const uint8_t *data, size_t len, uint8_t out_crc[2]) {
    uint8_t irq = 0u;
    uint32_t start_ms;
    uint32_t iters = 0u;

    if (dev == NULL || data == NULL || out_crc == NULL || len == 0u || len > MFRC522_FIFO_SIZE) {
        return MFRC522_ERR_INVALID_ARG;
    }

    if (!mfrc522_write_reg(dev, MFRC522_REG_COMMAND, MFRC522_CMD_IDLE) ||
        !mfrc522_write_reg(dev, MFRC522_REG_DIV_IRQ, BIT_CRC_IRQ) ||
        !mfrc522_write_reg(dev, MFRC522_REG_FIFO_LEVEL, BIT_FLUSH_BUF) ||
        !mfrc522_write_reg_buf(dev, MFRC522_REG_FIFO_DATA, data, len) ||
        !mfrc522_write_reg(dev, MFRC522_REG_COMMAND, MFRC522_CMD_CALC_CRC)) {
        return MFRC522_ERR_COMM;
    }

    start_ms = (dev->time.ticks_ms != NULL) ? dev->time.ticks_ms() : 0u;
    for (;;) {
        if (!mfrc522_read_reg(dev, MFRC522_REG_DIV_IRQ, &irq)) {
            return MFRC522_ERR_COMM;
        }
        if ((irq & BIT_CRC_IRQ) != 0u) {
            break;
        }
        if (timeout_expired(dev, start_ms, 20u, &iters)) {
            (void)mfrc522_write_reg(dev, MFRC522_REG_COMMAND, MFRC522_CMD_IDLE);
            return MFRC522_ERR_TIMEOUT;
        }
    }

    if (!mfrc522_write_reg(dev, MFRC522_REG_COMMAND, MFRC522_CMD_IDLE) ||
        !mfrc522_read_reg(dev, MFRC522_REG_CRC_RESULT_L, &out_crc[0]) ||
        !mfrc522_read_reg(dev, MFRC522_REG_CRC_RESULT_H, &out_crc[1])) {
        return MFRC522_ERR_COMM;
    }
    return MFRC522_OK;
}

static mfrc522_status_t communicate_picc(const mfrc522_t *dev, uint8_t command, uint8_t wait_irq,
                                         const uint8_t *tx_data, size_t tx_len,
                                         uint8_t *rx_data, size_t *rx_len,
                                         uint8_t tx_last_bits, uint8_t *rx_valid_bits,
                                         bool check_crc) {
    uint8_t irq = 0u;
    uint8_t err = 0u;
    uint8_t fifo_len = 0u;
    uint8_t ctrl = 0u;
    size_t cap = (rx_len != NULL) ? *rx_len : 0u;
    uint32_t start_ms;
    uint32_t iters = 0u;

    if (dev == NULL || tx_data == NULL || tx_len == 0u || tx_len > MFRC522_FIFO_SIZE) {
        return MFRC522_ERR_INVALID_ARG;
    }

    if (!mfrc522_write_reg(dev, MFRC522_REG_COMMAND, MFRC522_CMD_IDLE) ||
        !mfrc522_write_reg(dev, MFRC522_REG_COM_IRQ, 0x7Fu) ||
        !mfrc522_write_reg(dev, MFRC522_REG_FIFO_LEVEL, BIT_FLUSH_BUF) ||
        !mfrc522_write_reg_buf(dev, MFRC522_REG_FIFO_DATA, tx_data, tx_len) ||
        !mfrc522_write_reg(dev, MFRC522_REG_BIT_FRAMING, (uint8_t)(tx_last_bits & 0x07u)) ||
        !mfrc522_write_reg(dev, MFRC522_REG_COMMAND, command)) {
        return MFRC522_ERR_COMM;
    }

    if (command == MFRC522_CMD_TRANSCEIVE) {
        if (!mfrc522_set_bitmask(dev, MFRC522_REG_BIT_FRAMING, BIT_START_SEND)) {
            return MFRC522_ERR_COMM;
        }
    }

    start_ms = (dev->time.ticks_ms != NULL) ? dev->time.ticks_ms() : 0u;
    for (;;) {
        if (!mfrc522_read_reg(dev, MFRC522_REG_COM_IRQ, &irq)) {
            return MFRC522_ERR_COMM;
        }
        if ((irq & wait_irq) != 0u) {
            break;
        }
        if ((irq & BIT_TIMER_IRQ) != 0u) {
            return MFRC522_ERR_NO_TAG;
        }
        if (timeout_expired(dev, start_ms, 40u, &iters)) {
            (void)mfrc522_write_reg(dev, MFRC522_REG_COMMAND, MFRC522_CMD_IDLE);
            return MFRC522_ERR_TIMEOUT;
        }
    }

    if (!mfrc522_read_reg(dev, MFRC522_REG_ERROR, &err)) {
        return MFRC522_ERR_COMM;
    }
    if ((err & (ERR_BUF_OVFL | ERR_PARITY | ERR_PROTOCOL)) != 0u) {
        return MFRC522_ERR_COMM;
    }
    if ((err & ERR_COLL) != 0u) {
        return MFRC522_ERR_COLLISION;
    }
    if ((err & ERR_CRC) != 0u) {
        return MFRC522_ERR_CRC;
    }

    if (rx_len != NULL) {
        if (!mfrc522_read_reg(dev, MFRC522_REG_FIFO_LEVEL, &fifo_len)) {
            return MFRC522_ERR_COMM;
        }
        if (fifo_len > MFRC522_FIFO_SIZE) {
            fifo_len = MFRC522_FIFO_SIZE;
        }
        if (rx_data != NULL && fifo_len > 0u) {
            size_t to_read = (fifo_len <= cap) ? fifo_len : cap;
            if (!mfrc522_read_reg_buf(dev, MFRC522_REG_FIFO_DATA, rx_data, to_read)) {
                return MFRC522_ERR_COMM;
            }
            *rx_len = to_read;
        } else {
            *rx_len = fifo_len;
        }
    }

    if (rx_valid_bits != NULL) {
        if (!mfrc522_read_reg(dev, MFRC522_REG_CONTROL, &ctrl)) {
            return MFRC522_ERR_COMM;
        }
        *rx_valid_bits = (uint8_t)(ctrl & 0x07u);
    }

    if (check_crc && rx_data != NULL && rx_len != NULL && *rx_len >= 2u) {
        uint8_t crc[2];
        size_t payload_len = *rx_len - 2u;
        if (payload_len == 0u) {
            return MFRC522_ERR_CRC;
        }
        mfrc522_status_t cst = mfrc522_calc_crc(dev, rx_data, payload_len, crc);
        if (cst != MFRC522_OK) {
            return cst;
        }
        if (rx_data[payload_len] != crc[0] || rx_data[payload_len + 1u] != crc[1]) {
            return MFRC522_ERR_CRC;
        }
    }

    return MFRC522_OK;
}

mfrc522_status_t mfrc522_transceive(const mfrc522_t *dev,
                                    const uint8_t *tx_data, size_t tx_len,
                                    uint8_t *rx_data, size_t *rx_len,
                                    uint8_t tx_last_bits, uint8_t *rx_valid_bits,
                                    bool check_crc) {
    return communicate_picc(dev, MFRC522_CMD_TRANSCEIVE, (uint8_t)(BIT_RX_IRQ | BIT_IDLE_IRQ),
                            tx_data, tx_len, rx_data, rx_len, tx_last_bits, rx_valid_bits, check_crc);
}

mfrc522_status_t mfrc522_request(const mfrc522_t *dev, uint8_t req_mode, uint8_t out_atqa[2]) {
    uint8_t cmd = req_mode;
    uint8_t rx[4];
    size_t rx_len = sizeof(rx);
    uint8_t valid_bits = 0u;
    mfrc522_status_t st;

    if (dev == NULL || out_atqa == NULL) {
        return MFRC522_ERR_INVALID_ARG;
    }

    /* ValuesAfterColl = 1 before REQA/WUPA */
    if (!mfrc522_clear_bitmask(dev, MFRC522_REG_COLL, 0x80u)) {
        return MFRC522_ERR_COMM;
    }

    st = mfrc522_transceive(dev, &cmd, 1u, rx, &rx_len, 7u, &valid_bits, false);
    if (st != MFRC522_OK) {
        return st;
    }
    if (rx_len != 2u || valid_bits != 0u) {
        return MFRC522_ERR_COMM;
    }

    out_atqa[0] = rx[0];
    out_atqa[1] = rx[1];
    return MFRC522_OK;
}

static mfrc522_status_t anticoll_level(const mfrc522_t *dev, uint8_t sel_cmd, uint8_t out_uid_bcc[5]) {
    uint8_t tx[2];
    size_t rx_len = 5u;
    uint8_t valid_bits = 0u;
    mfrc522_status_t st;

    if (!mfrc522_clear_bitmask(dev, MFRC522_REG_COLL, 0x80u)) {
        return MFRC522_ERR_COMM;
    }

    tx[0] = sel_cmd;
    tx[1] = 0x20u; /* NVB = 2 bytes, 0 bits */

    st = mfrc522_transceive(dev, tx, 2u, out_uid_bcc, &rx_len, 0u, &valid_bits, false);
    if (st != MFRC522_OK) {
        return st;
    }
    if (rx_len != 5u || valid_bits != 0u) {
        return MFRC522_ERR_COMM;
    }
    if ((uint8_t)(out_uid_bcc[0] ^ out_uid_bcc[1] ^ out_uid_bcc[2] ^ out_uid_bcc[3]) != out_uid_bcc[4]) {
        return MFRC522_ERR_COMM;
    }
    return MFRC522_OK;
}

static mfrc522_status_t select_level(const mfrc522_t *dev, uint8_t sel_cmd,
                                     const uint8_t uid_bcc[5], uint8_t *out_sak) {
    uint8_t tx[9];
    uint8_t rx[3];
    size_t rx_len = sizeof(rx);
    uint8_t valid_bits = 0u;
    mfrc522_status_t st;

    tx[0] = sel_cmd;
    tx[1] = 0x70u; /* NVB = 7 bytes complete */
    for (uint8_t i = 0u; i < 5u; i++) {
        tx[2u + i] = uid_bcc[i];
    }

    st = mfrc522_calc_crc(dev, tx, 7u, &tx[7]);
    if (st != MFRC522_OK) {
        return st;
    }

    st = mfrc522_transceive(dev, tx, 9u, rx, &rx_len, 0u, &valid_bits, true);
    if (st != MFRC522_OK) {
        return st;
    }
    if (rx_len != 3u || valid_bits != 0u) {
        return MFRC522_ERR_COMM;
    }

    *out_sak = rx[0];
    return MFRC522_OK;
}

mfrc522_status_t mfrc522_select_card(const mfrc522_t *dev, mfrc522_uid_t *out_uid) {
    static const uint8_t CL_CMDS[3] = {
        MFRC522_PICC_SEL_CL1,
        MFRC522_PICC_SEL_CL2,
        MFRC522_PICC_SEL_CL3,
    };
    uint8_t offset = 0u;

    if (dev == NULL || out_uid == NULL) {
        return MFRC522_ERR_INVALID_ARG;
    }

    out_uid->size = 0u;
    out_uid->sak = 0u;

    for (uint8_t level = 0u; level < 3u; level++) {
        uint8_t uid_bcc[5];
        uint8_t sak = 0u;
        mfrc522_status_t st = anticoll_level(dev, CL_CMDS[level], uid_bcc);
        if (st != MFRC522_OK) {
            return st;
        }
        st = select_level(dev, CL_CMDS[level], uid_bcc, &sak);
        if (st != MFRC522_OK) {
            return st;
        }

        if ((sak & 0x04u) != 0u && uid_bcc[0] == MFRC522_PICC_CT && level < 2u) {
            for (uint8_t i = 1u; i < 4u; i++) {
                out_uid->bytes[offset++] = uid_bcc[i];
            }
        } else {
            for (uint8_t i = 0u; i < 4u; i++) {
                out_uid->bytes[offset++] = uid_bcc[i];
            }
            out_uid->size = offset;
            out_uid->sak = sak;
            return MFRC522_OK;
        }
    }

    return MFRC522_ERR_COMM;
}

mfrc522_status_t mfrc522_read_uid(const mfrc522_t *dev, mfrc522_uid_t *out_uid) {
    uint8_t atqa[2];
    mfrc522_status_t st;

    if (dev == NULL || out_uid == NULL) {
        return MFRC522_ERR_INVALID_ARG;
    }

    st = mfrc522_request(dev, MFRC522_PICC_REQA, atqa);
    if (st != MFRC522_OK) {
        return st;
    }
    return mfrc522_select_card(dev, out_uid);
}

mfrc522_status_t mfrc522_halt(const mfrc522_t *dev) {
    uint8_t tx[4] = {MFRC522_PICC_HLTA, 0x00u, 0x00u, 0x00u};
    uint8_t rx[2];
    size_t rx_len = sizeof(rx);
    mfrc522_status_t st;

    if (dev == NULL) {
        return MFRC522_ERR_INVALID_ARG;
    }

    st = mfrc522_calc_crc(dev, tx, 2u, &tx[2]);
    if (st != MFRC522_OK) {
        return st;
    }

    /* Per ISO/IEC 14443-3, a PICC does not reply to HLTA -> timeout/no_tag means success */
    st = mfrc522_transceive(dev, tx, 4u, rx, &rx_len, 0u, NULL, false);
    if (st == MFRC522_ERR_NO_TAG || st == MFRC522_ERR_TIMEOUT) {
        return MFRC522_OK;
    }
    return st;
}

mfrc522_status_t mfrc522_auth(const mfrc522_t *dev, uint8_t auth_mode, uint8_t block_addr,
                              const uint8_t key[6], const mfrc522_uid_t *uid) {
    uint8_t buf[12];
    uint8_t status2 = 0u;
    size_t uid_off;
    mfrc522_status_t st;

    if (dev == NULL || key == NULL || uid == NULL || uid->size < 4u || uid->size > 10u) {
        return MFRC522_ERR_INVALID_ARG;
    }
    if (auth_mode != MFRC522_PICC_AUTH_KEY_A && auth_mode != MFRC522_PICC_AUTH_KEY_B) {
        return MFRC522_ERR_INVALID_ARG;
    }

    /* RC522.PDF Section 10.3.1.9 (p. 69): 12 bytes written to FIFO before MFAuthent */
    buf[0] = auth_mode;
    buf[1] = block_addr;
    for (uint8_t i = 0u; i < 6u; i++) {
        buf[2u + i] = key[i];
    }
    uid_off = (size_t)(uid->size - 4u);
    for (uint8_t i = 0u; i < 4u; i++) {
        buf[8u + i] = uid->bytes[uid_off + i];
    }

    st = communicate_picc(dev, MFRC522_CMD_MF_AUTHENT, BIT_IDLE_IRQ,
                          buf, sizeof(buf), NULL, NULL, 0u, NULL, false);
    if (st != MFRC522_OK) {
        return st;
    }
    if (!mfrc522_read_reg(dev, MFRC522_REG_STATUS2, &status2)) {
        return MFRC522_ERR_COMM;
    }
    return ((status2 & BIT_CRYPTO1_ON) != 0u) ? MFRC522_OK : MFRC522_ERR_COMM;
}

bool mfrc522_stop_crypto1(const mfrc522_t *dev) {
    return mfrc522_clear_bitmask(dev, MFRC522_REG_STATUS2, BIT_CRYPTO1_ON);
}

mfrc522_status_t mfrc522_read_block(const mfrc522_t *dev, uint8_t block_addr, uint8_t out_data[16]) {
    uint8_t tx[4] = {MFRC522_PICC_READ, block_addr, 0x00u, 0x00u};
    uint8_t rx[18];
    size_t rx_len = sizeof(rx);
    mfrc522_status_t st;

    if (dev == NULL || out_data == NULL) {
        return MFRC522_ERR_INVALID_ARG;
    }

    st = mfrc522_calc_crc(dev, tx, 2u, &tx[2]);
    if (st != MFRC522_OK) {
        return st;
    }

    st = mfrc522_transceive(dev, tx, 4u, rx, &rx_len, 0u, NULL, true);
    if (st != MFRC522_OK) {
        return st;
    }
    if (rx_len != 18u) {
        return MFRC522_ERR_COMM;
    }

    for (uint8_t i = 0u; i < 16u; i++) {
        out_data[i] = rx[i];
    }
    return MFRC522_OK;
}

static mfrc522_status_t mifare_ack_transceive(const mfrc522_t *dev, const uint8_t *tx, size_t len) {
    uint8_t rx[4];
    size_t rx_len = sizeof(rx);
    uint8_t valid_bits = 0u;
    mfrc522_status_t st;

    st = mfrc522_transceive(dev, tx, len, rx, &rx_len, 0u, &valid_bits, false);
    if (st != MFRC522_OK) {
        return st;
    }
    /* MIFARE ACK is a 4-bit frame equal to 0x0A */
    if (rx_len != 1u || valid_bits != 4u || (rx[0] & 0x0Fu) != 0x0Au) {
        return MFRC522_ERR_COMM;
    }
    return MFRC522_OK;
}

mfrc522_status_t mfrc522_write_block(const mfrc522_t *dev, uint8_t block_addr, const uint8_t data[16]) {
    uint8_t cmd[4] = {MFRC522_PICC_WRITE, block_addr, 0x00u, 0x00u};
    uint8_t payload[18];
    mfrc522_status_t st;

    if (dev == NULL || data == NULL) {
        return MFRC522_ERR_INVALID_ARG;
    }

    st = mfrc522_calc_crc(dev, cmd, 2u, &cmd[2]);
    if (st != MFRC522_OK) {
        return st;
    }
    st = mifare_ack_transceive(dev, cmd, 4u);
    if (st != MFRC522_OK) {
        return st;
    }

    for (uint8_t i = 0u; i < 16u; i++) {
        payload[i] = data[i];
    }
    st = mfrc522_calc_crc(dev, payload, 16u, &payload[16]);
    if (st != MFRC522_OK) {
        return st;
    }
    return mifare_ack_transceive(dev, payload, sizeof(payload));
}
