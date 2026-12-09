/*
 * hal_if.h - Minimal platform-agnostic hardware abstraction callbacks (C99)
 * Shared by all drivers in c_drivers/ so they compile unchanged across STM32 families
 * and host unit tests.
 */
#ifndef HAL_IF_H
#define HAL_IF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    void (*delay_ms)(uint32_t ms);
    void (*delay_us)(uint32_t us);
    uint32_t (*ticks_ms)(void);
    uint64_t (*ticks_us)(void);
} hal_time_t;

typedef struct {
    void *ctx;
    /* Write raw `len` bytes to 7-bit I2C address `addr7`. Returns true on ACK. */
    bool (*write)(void *ctx, uint8_t addr7, const uint8_t *data, size_t len);
    /* Optional: read `len` bytes from 8-bit register/memory address `mem_addr`. */
    bool (*mem_read)(void *ctx, uint8_t addr7, uint8_t mem_addr, uint8_t *data, size_t len);
    /* Optional: check whether device ACKs its 7-bit address (used for EEPROM ACK polling). */
    bool (*is_ready)(void *ctx, uint8_t addr7);
    /* Optional: reset/recover I2C peripheral after timeout or busy lockup. */
    void (*recover)(void *ctx);
} hal_i2c_t;

typedef struct {
    void *ctx;
    void (*write)(void *ctx, bool level);
    bool (*read)(void *ctx);
} hal_gpio_t;

typedef struct {
    void *ctx;
    /* Set PWM pulse width in microseconds (0 disables output). */
    void (*set_pulse_us)(void *ctx, uint32_t pulse_us);
} hal_pwm_t;

typedef struct {
    void *ctx;
    /* Return calibrated ADC input voltage in millivolts. */
    uint32_t (*read_mv)(void *ctx);
} hal_adc_t;

typedef struct {
    void *ctx;
    /*
     * Full-duplex SPI transfer of `len` bytes (CS/NSS is controlled by the driver).
     * `tx` may be NULL (clocks out 0x00 dummy bytes); `rx` may be NULL (ignores MISO).
     */
    bool (*transfer)(void *ctx, const uint8_t *tx, uint8_t *rx, size_t len);
} hal_spi_t;

#ifdef __cplusplus
}
#endif

#endif /* HAL_IF_H */
