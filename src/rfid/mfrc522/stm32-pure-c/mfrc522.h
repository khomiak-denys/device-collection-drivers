/*
 * mfrc522.h - Portable C99 driver for NXP MFRC522 (RC522) 13.56 MHz RFID/NFC reader
 *
 * Pure C99 with hardware access solely through hal_if.h callbacks (hal_spi_t, hal_gpio_t, hal_time_t).
 * Reference: RC522.PDF (NXP MFRC522 Rev. 3.4, Sections 8.1.2, 8.5-8.8, 9, 10).
 * Operating voltage: 2.5 - 3.6 V (typ 3.3 V; NOT 5 V tolerant). SPI Mode 0, MSB first, up to 10 Mbit/s.
 */
#ifndef MFRC522_H
#define MFRC522_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "hal_if.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MFRC522_FIFO_SIZE        64u    /* RC522.PDF Section 8.3 */
#define MFRC522_DEFAULT_I2C_ADDR 0x28u  /* RC522.PDF Section 8.1.4.5: EA=0, ADR[2:0]=000 */

/* MFRC522 Register Addresses (RC522.PDF Table 20, pp. 34-35) */
#define MFRC522_REG_COMMAND      0x01u
#define MFRC522_REG_COM_IEN      0x02u
#define MFRC522_REG_DIV_IEN      0x03u
#define MFRC522_REG_COM_IRQ      0x04u
#define MFRC522_REG_DIV_IRQ      0x05u
#define MFRC522_REG_ERROR        0x06u
#define MFRC522_REG_STATUS1      0x07u
#define MFRC522_REG_STATUS2      0x08u
#define MFRC522_REG_FIFO_DATA    0x09u
#define MFRC522_REG_FIFO_LEVEL   0x0Au
#define MFRC522_REG_WATER_LEVEL  0x0Bu
#define MFRC522_REG_CONTROL      0x0Cu
#define MFRC522_REG_BIT_FRAMING  0x0Du
#define MFRC522_REG_COLL         0x0Eu

#define MFRC522_REG_MODE         0x11u
#define MFRC522_REG_TX_MODE      0x12u
#define MFRC522_REG_RX_MODE      0x13u
#define MFRC522_REG_TX_CONTROL   0x14u
#define MFRC522_REG_TX_ASK       0x15u
#define MFRC522_REG_TX_SEL       0x16u
#define MFRC522_REG_RX_SEL       0x17u
#define MFRC522_REG_RX_THRESHOLD 0x18u
#define MFRC522_REG_DEMOD        0x19u
#define MFRC522_REG_MF_TX        0x1Cu
#define MFRC522_REG_MF_RX        0x1Du
#define MFRC522_REG_SERIAL_SPEED 0x1Fu

#define MFRC522_REG_CRC_RESULT_H 0x21u
#define MFRC522_REG_CRC_RESULT_L 0x22u
#define MFRC522_REG_MOD_WIDTH    0x24u
#define MFRC522_REG_RF_CFG       0x26u
#define MFRC522_REG_GS_N         0x27u
#define MFRC522_REG_CW_GS_P      0x28u
#define MFRC522_REG_MOD_GS_P     0x29u
#define MFRC522_REG_T_MODE       0x2Au
#define MFRC522_REG_T_PRESCALER  0x2Bu
#define MFRC522_REG_T_RELOAD_H   0x2Cu
#define MFRC522_REG_T_RELOAD_L   0x2Du
#define MFRC522_REG_T_CNT_VAL_H  0x2Eu
#define MFRC522_REG_T_CNT_VAL_L  0x2Fu

#define MFRC522_REG_AUTO_TEST    0x36u
#define MFRC522_REG_VERSION      0x37u

/* MFRC522 Commands (RC522.PDF Table 149, p. 67) */
#define MFRC522_CMD_IDLE         0x00u
#define MFRC522_CMD_MEM          0x01u
#define MFRC522_CMD_GEN_RAND_ID  0x02u
#define MFRC522_CMD_CALC_CRC     0x03u
#define MFRC522_CMD_TRANSMIT     0x04u
#define MFRC522_CMD_NO_CMD_CHG   0x07u
#define MFRC522_CMD_RECEIVE      0x08u
#define MFRC522_CMD_TRANSCEIVE   0x0Cu
#define MFRC522_CMD_MF_AUTHENT   0x0Eu
#define MFRC522_CMD_SOFT_RESET   0x0Fu

/* ISO/IEC 14443-A & MIFARE PICC commands */
#define MFRC522_PICC_REQA        0x26u
#define MFRC522_PICC_WUPA        0x52u
#define MFRC522_PICC_CT          0x88u
#define MFRC522_PICC_SEL_CL1     0x93u
#define MFRC522_PICC_SEL_CL2     0x95u
#define MFRC522_PICC_SEL_CL3     0x97u
#define MFRC522_PICC_HLTA        0x50u
#define MFRC522_PICC_AUTH_KEY_A  0x60u
#define MFRC522_PICC_AUTH_KEY_B  0x61u
#define MFRC522_PICC_READ        0x30u
#define MFRC522_PICC_WRITE       0xA0u

typedef enum {
    MFRC522_OK = 0,
    MFRC522_ERR_NO_TAG,
    MFRC522_ERR_TIMEOUT,
    MFRC522_ERR_COLLISION,
    MFRC522_ERR_CRC,
    MFRC522_ERR_COMM,
    MFRC522_ERR_INVALID_ARG,
} mfrc522_status_t;

typedef struct {
    uint8_t bytes[10]; /* 4-, 7-, or 10-byte UID */
    uint8_t size;
    uint8_t sak;
} mfrc522_uid_t;

typedef struct {
    bool use_i2c;
    hal_spi_t spi;
    hal_gpio_t cs;
    hal_i2c_t i2c;
    uint8_t i2c_addr;
    hal_gpio_t rst;
    bool has_rst;
    hal_time_t time;
} mfrc522_t;

/*
 * Initialize MFRC522 over SPI (Mode 0, MSB first).
 * Pass rst_opt = NULL if NRSTPD/RST is tied HIGH (uses SoftReset instead).
 */
bool mfrc522_init(mfrc522_t *dev, hal_spi_t spi, hal_gpio_t cs,
                  const hal_gpio_t *rst_opt, hal_time_t time_if);

/*
 * Initialize MFRC522 over I2C (up to 400 kHz Fast mode; default addr7 = 0x28).
 * Pass rst_opt = NULL if NRSTPD/RST is tied HIGH (uses SoftReset instead).
 */
bool mfrc522_init_i2c(mfrc522_t *dev, hal_i2c_t i2c, uint8_t addr7,
                      const hal_gpio_t *rst_opt, hal_time_t time_if);

bool mfrc522_read_reg(const mfrc522_t *dev, uint8_t reg, uint8_t *out_val);
bool mfrc522_write_reg(const mfrc522_t *dev, uint8_t reg, uint8_t val);
bool mfrc522_read_reg_buf(const mfrc522_t *dev, uint8_t reg, uint8_t *buf, size_t len);
bool mfrc522_write_reg_buf(const mfrc522_t *dev, uint8_t reg, const uint8_t *buf, size_t len);
bool mfrc522_set_bitmask(const mfrc522_t *dev, uint8_t reg, uint8_t mask);
bool mfrc522_clear_bitmask(const mfrc522_t *dev, uint8_t reg, uint8_t mask);

bool mfrc522_soft_reset(const mfrc522_t *dev);
bool mfrc522_get_version(const mfrc522_t *dev, uint8_t *out_version);

bool mfrc522_antenna_on(const mfrc522_t *dev);
bool mfrc522_antenna_off(const mfrc522_t *dev);
/* Set receiver gain 0..7 (18..48 dB per RC522.PDF Table 98, p. 56). */
bool mfrc522_set_antenna_gain(const mfrc522_t *dev, uint8_t gain);
bool mfrc522_get_antenna_gain(const mfrc522_t *dev, uint8_t *out_gain);

/* Soft power-down (or hard power-down if rst pin was provided and hard=true). */
bool mfrc522_power_down(const mfrc522_t *dev, bool hard);
bool mfrc522_wake_up(const mfrc522_t *dev);

mfrc522_status_t mfrc522_calc_crc(const mfrc522_t *dev, const uint8_t *data, size_t len, uint8_t out_crc[2]);

/*
 * Transceive bytes with a PICC via the 64-byte FIFO.
 * `rx_len` is [in/out] buffer capacity / received byte count (may be NULL if no RX needed).
 */
mfrc522_status_t mfrc522_transceive(const mfrc522_t *dev,
                                    const uint8_t *tx_data, size_t tx_len,
                                    uint8_t *rx_data, size_t *rx_len,
                                    uint8_t tx_last_bits, uint8_t *rx_valid_bits,
                                    bool check_crc);

/* Send REQA (0x26) or WUPA (0x52); returns 2-byte ATQA on MFRC522_OK. */
mfrc522_status_t mfrc522_request(const mfrc522_t *dev, uint8_t req_mode, uint8_t out_atqa[2]);

/* Perform anticollision + full cascade select (4-, 7-, or 10-byte UID). */
mfrc522_status_t mfrc522_select_card(const mfrc522_t *dev, mfrc522_uid_t *out_uid);

/* Convenience helper: REQA + cascade select. */
mfrc522_status_t mfrc522_read_uid(const mfrc522_t *dev, mfrc522_uid_t *out_uid);

/* Put active PICC into HALT state (HLTA). */
mfrc522_status_t mfrc522_halt(const mfrc522_t *dev);

/* Authenticate MIFARE Classic block (`MFRC522_PICC_AUTH_KEY_A` or `_B`, 6-byte key). */
mfrc522_status_t mfrc522_auth(const mfrc522_t *dev, uint8_t auth_mode, uint8_t block_addr,
                              const uint8_t key[6], const mfrc522_uid_t *uid);

/* Clear MFCrypto1On bit after MIFARE session before talking to another card. */
bool mfrc522_stop_crypto1(const mfrc522_t *dev);

/* Read/write a 16-byte MIFARE block (requires prior authentication on MIFARE Classic). */
mfrc522_status_t mfrc522_read_block(const mfrc522_t *dev, uint8_t block_addr, uint8_t out_data[16]);
mfrc522_status_t mfrc522_write_block(const mfrc522_t *dev, uint8_t block_addr, const uint8_t data[16]);

#ifdef __cplusplus
}
#endif

#endif /* MFRC522_H */
