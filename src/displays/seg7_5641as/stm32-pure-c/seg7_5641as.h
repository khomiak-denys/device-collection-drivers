/*
 * seg7_5641as.h - Portable C99 driver for XLITX 5641AS 4-digit 7-segment LED display
 *
 * Datasheet (5641AS.pdf, pp. 1-3):
 *   - 0.56-inch (14.2 mm) 4-digit Ultra-Bright Red Common-Cathode (CC) display
 *   - VF = 1.8 V typ (IF = 10 mA), Iaf max = 30 mA DC, Ipf = 200 mA (1/10 duty, 10 kHz)
 *   - Pinout: A=11, B=7, C=4, D=2, E=1, F=10, G=5, DP=3; DIG1=12, DIG2=9, DIG3=8, DIG4=6
 */
#ifndef SEG7_5641AS_H
#define SEG7_5641AS_H

#include <stdbool.h>
#include <stdint.h>
#include "hal_if.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SEG7_5641AS_DIGITS           4u
#define SEG7_5641AS_SEGMENTS         8u
#define SEG7_5641AS_DEFAULT_DIGIT_US 2500u /* 2.5 ms/digit -> 100 Hz full refresh */

/* Segment bitmask layout (matches MicroPython driver) */
#define SEG7_5641AS_BIT_A  0x01u
#define SEG7_5641AS_BIT_B  0x02u
#define SEG7_5641AS_BIT_C  0x04u
#define SEG7_5641AS_BIT_D  0x08u
#define SEG7_5641AS_BIT_E  0x10u
#define SEG7_5641AS_BIT_F  0x20u
#define SEG7_5641AS_BIT_G  0x40u
#define SEG7_5641AS_BIT_DP 0x80u

/* Default polarity for 5641AS Common-Cathode direct GPIO drive */
#define SEG7_5641AS_SEG_ACTIVE_HIGH true
#define SEG7_5641AS_DIG_ACTIVE_HIGH false

typedef struct {
    hal_gpio_t seg[SEG7_5641AS_SEGMENTS];   /* A, B, C, D, E, F, G, DP (DP.write may be NULL) */
    hal_gpio_t digit[SEG7_5641AS_DIGITS];   /* DIG1 (leftmost) .. DIG4 (rightmost) */
    hal_time_t time;
    bool seg_active_high;
    bool digit_active_high;
    volatile bool enabled;
    volatile uint8_t buf[SEG7_5641AS_DIGITS];
    uint8_t active_digit;
    uint64_t last_step_us;
    uint32_t last_step_ms;
    bool poll_started;
} seg7_5641as_t;

/*
 * Initialize the 5641AS driver and blank all digit/segment outputs.
 * seg_pins order: {A, B, C, D, E, F, G, DP}; seg_pins[7].write may be NULL if DP is unused.
 * digit_pins order: {DIG1, DIG2, DIG3, DIG4} left-to-right.
 */
void seg7_5641as_init(seg7_5641as_t *dev,
                      const hal_gpio_t seg_pins[SEG7_5641AS_SEGMENTS],
                      const hal_gpio_t digit_pins[SEG7_5641AS_DIGITS],
                      hal_time_t time_if,
                      bool seg_active_high,
                      bool digit_active_high);

/* Encode a single ASCII character into a 7-segment bitmask (0x00 if unsupported). */
uint8_t seg7_5641as_encode_char(char ch);

/* Clear all 4 digit buffers to 0x00 (keeps enabled state). */
void seg7_5641as_clear(seg7_5641as_t *dev);

/* Disable display output and immediately blank all GPIOs (preserves buffer). */
void seg7_5641as_off(seg7_5641as_t *dev);

/* Enable or disable display output; disabling blanks all GPIOs immediately. */
void seg7_5641as_set_enabled(seg7_5641as_t *dev, bool on);

/* Set raw segment bitmask at digit position 0..3. Returns false if pos >= 4. */
bool seg7_5641as_set_raw(seg7_5641as_t *dev, uint8_t pos, uint8_t mask);

/* Set or clear decimal point at digit position 0..3. Returns false if pos >= 4. */
bool seg7_5641as_set_dp(seg7_5641as_t *dev, uint8_t pos, bool on);

/* Render up to 4 characters L->R; inline '.' attaches DP to the preceding digit. */
void seg7_5641as_show_text(seg7_5641as_t *dev, const char *text);

/* Render signed integer in range -999..9999. Out of range displays "----" and returns false. */
bool seg7_5641as_show_int(seg7_5641as_t *dev, int32_t value, bool leading_zeros);

/* Render float with decimals in 0..3. Out of range / invalid displays "----" and returns false. */
bool seg7_5641as_show_float(seg7_5641as_t *dev, float value, uint8_t decimals);

/* Render unsigned 16-bit integer as 4 hex digits (0-9, A, b, C, d, E, F). */
void seg7_5641as_show_hex(seg7_5641as_t *dev, uint16_t value, bool leading_zeros);

/* Render two 2-digit numbers (0..99) as LL.RR (DP on digit 1 when dot is true). */
bool seg7_5641as_show_clock(seg7_5641as_t *dev, uint8_t left, uint8_t right, bool dot);

/*
 * Advance multiplexing by one digit (ISR-safe, no delays or allocations).
 * Call periodically from a timer interrupt (recommended ~2-2.5 ms per digit).
 */
void seg7_5641as_step(seg7_5641as_t *dev);

/*
 * Non-blocking polling helper for main-loop multiplexing.
 * Calls seg7_5641as_step() when `digit_us` microseconds have elapsed and returns true.
 * Uses time.ticks_us when available, falling back to time.ticks_ms.
 */
bool seg7_5641as_poll(seg7_5641as_t *dev, uint32_t digit_us);

#ifdef __cplusplus
}
#endif

#endif /* SEG7_5641AS_H */
