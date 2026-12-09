/*
 * seg7_5641as.c - Portable C99 driver for XLITX 5641AS 4-digit 7-segment LED display
 *
 * Pure C99 with hardware access solely through hal_if.h callbacks.
 * Multiplexes 4 digits with anti-ghosting blanking before switching active digit.
 * Reference: 5641AS.pdf (pp. 1-3, Common-Cathode 4-digit 0.56" Red LED display).
 */
#include "seg7_5641as.h"

static const uint8_t SEG7_DIGIT_FONT[10] = {
    0x3Fu, /* 0 */
    0x06u, /* 1 */
    0x5Bu, /* 2 */
    0x4Fu, /* 3 */
    0x66u, /* 4 */
    0x6Du, /* 5 */
    0x7Du, /* 6 */
    0x07u, /* 7 */
    0x7Fu, /* 8 */
    0x6Fu, /* 9 */
};

static const uint8_t SEG7_HEX_FONT[16] = {
    0x3Fu, /* 0 */
    0x06u, /* 1 */
    0x5Bu, /* 2 */
    0x4Fu, /* 3 */
    0x66u, /* 4 */
    0x6Du, /* 5 */
    0x7Du, /* 6 */
    0x07u, /* 7 */
    0x7Fu, /* 8 */
    0x6Fu, /* 9 */
    0x77u, /* A */
    0x7Cu, /* b */
    0x39u, /* C */
    0x5Eu, /* d */
    0x79u, /* E */
    0x71u, /* F */
};

static void write_gpio_safe(hal_gpio_t pin, bool level) {
    if (pin.write != NULL) {
        pin.write(pin.ctx, level);
    }
}

static void all_digits_off(const seg7_5641as_t *dev) {
    bool inactive = !dev->digit_active_high;
    for (uint8_t d = 0u; d < SEG7_5641AS_DIGITS; d++) {
        write_gpio_safe(dev->digit[d], inactive);
    }
}

static void write_segments(const seg7_5641as_t *dev, uint8_t mask) {
    for (uint8_t s = 0u; s < SEG7_5641AS_SEGMENTS; s++) {
        bool on = ((mask >> s) & 0x01u) != 0u;
        bool level = dev->seg_active_high ? on : !on;
        write_gpio_safe(dev->seg[s], level);
    }
}

static void write_dashes(seg7_5641as_t *dev) {
    for (uint8_t d = 0u; d < SEG7_5641AS_DIGITS; d++) {
        dev->buf[d] = SEG7_5641AS_BIT_G;
    }
}

static void commit_buf(seg7_5641as_t *dev, const uint8_t local[SEG7_5641AS_DIGITS]) {
    for (uint8_t d = 0u; d < SEG7_5641AS_DIGITS; d++) {
        dev->buf[d] = local[d];
    }
}

void seg7_5641as_init(seg7_5641as_t *dev,
                      const hal_gpio_t seg_pins[SEG7_5641AS_SEGMENTS],
                      const hal_gpio_t digit_pins[SEG7_5641AS_DIGITS],
                      hal_time_t time_if,
                      bool seg_active_high,
                      bool digit_active_high) {
    if (dev == NULL || seg_pins == NULL || digit_pins == NULL) {
        return;
    }

    for (uint8_t s = 0u; s < SEG7_5641AS_SEGMENTS; s++) {
        dev->seg[s] = seg_pins[s];
    }
    for (uint8_t d = 0u; d < SEG7_5641AS_DIGITS; d++) {
        dev->digit[d] = digit_pins[d];
        dev->buf[d] = 0u;
    }

    dev->time = time_if;
    dev->seg_active_high = seg_active_high;
    dev->digit_active_high = digit_active_high;
    dev->enabled = true;
    dev->active_digit = 0u;
    dev->last_step_us = 0u;
    dev->last_step_ms = 0u;
    dev->poll_started = false;

    all_digits_off(dev);
    write_segments(dev, 0u);
}

uint8_t seg7_5641as_encode_char(char ch) {
    if (ch >= '0' && ch <= '9') {
        return SEG7_DIGIT_FONT[(uint8_t)(ch - '0')];
    }
    switch (ch) {
        case 'A': case 'a': return 0x77u;
        case 'B': case 'b': return 0x7Cu;
        case 'C':           return 0x39u;
        case 'c':           return 0x58u;
        case 'D': case 'd': return 0x5Eu;
        case 'E': case 'e': return 0x79u;
        case 'F': case 'f': return 0x71u;
        case 'H':           return 0x76u;
        case 'h':           return 0x74u;
        case 'I':           return 0x30u;
        case 'J':           return 0x1Eu;
        case 'L':           return 0x38u;
        case 'n':           return 0x54u;
        case 'O':           return 0x3Fu;
        case 'o':           return 0x5Cu;
        case 'P': case 'p': return 0x73u;
        case 'q':           return 0x67u;
        case 'r':           return 0x50u;
        case 'S': case 's': return 0x6Du;
        case 'T': case 't': return 0x78u;
        case 'U':           return 0x3Eu;
        case 'u':           return 0x1Cu;
        case 'Y': case 'y': return 0x6Eu;
        case ' ':           return 0x00u;
        case '-':           return 0x40u;
        case '_':           return 0x08u;
        case '=':           return 0x48u;
        case '*':           return 0x63u; /* degree symbol */
        default:            return 0x00u;
    }
}

void seg7_5641as_clear(seg7_5641as_t *dev) {
    if (dev == NULL) {
        return;
    }
    for (uint8_t d = 0u; d < SEG7_5641AS_DIGITS; d++) {
        dev->buf[d] = 0u;
    }
}

void seg7_5641as_off(seg7_5641as_t *dev) {
    seg7_5641as_set_enabled(dev, false);
}

void seg7_5641as_set_enabled(seg7_5641as_t *dev, bool on) {
    if (dev == NULL) {
        return;
    }
    dev->enabled = on;
    if (!on) {
        all_digits_off(dev);
        write_segments(dev, 0u);
    }
}

bool seg7_5641as_set_raw(seg7_5641as_t *dev, uint8_t pos, uint8_t mask) {
    if (dev == NULL || pos >= SEG7_5641AS_DIGITS) {
        return false;
    }
    dev->buf[pos] = mask;
    return true;
}

bool seg7_5641as_set_dp(seg7_5641as_t *dev, uint8_t pos, bool on) {
    if (dev == NULL || pos >= SEG7_5641AS_DIGITS) {
        return false;
    }
    if (on) {
        dev->buf[pos] |= SEG7_5641AS_BIT_DP;
    } else {
        dev->buf[pos] &= (uint8_t)(~SEG7_5641AS_BIT_DP);
    }
    return true;
}

void seg7_5641as_show_text(seg7_5641as_t *dev, const char *text) {
    uint8_t local[SEG7_5641AS_DIGITS] = {0u, 0u, 0u, 0u};
    uint8_t pos = 0u;
    bool prev_can_take_dp = false;

    if (dev == NULL) {
        return;
    }

    if (text != NULL) {
        for (size_t i = 0u; text[i] != '\0'; i++) {
            char ch = text[i];
            if (ch == '.') {
                if (prev_can_take_dp && pos > 0u) {
                    local[pos - 1u] |= SEG7_5641AS_BIT_DP;
                    prev_can_take_dp = false;
                    continue;
                }
                if (pos >= SEG7_5641AS_DIGITS) {
                    break;
                }
                local[pos++] = SEG7_5641AS_BIT_DP;
                prev_can_take_dp = false;
            } else {
                if (pos >= SEG7_5641AS_DIGITS) {
                    break;
                }
                local[pos++] = seg7_5641as_encode_char(ch);
                prev_can_take_dp = true;
            }
        }
    }

    commit_buf(dev, local);
}

bool seg7_5641as_show_int(seg7_5641as_t *dev, int32_t value, bool leading_zeros) {
    uint8_t local[SEG7_5641AS_DIGITS] = {0u, 0u, 0u, 0u};
    bool neg = value < 0;
    uint32_t mag;

    if (dev == NULL) {
        return false;
    }
    if (value < -999 || value > 9999) {
        write_dashes(dev);
        return false;
    }

    mag = neg ? (uint32_t)(-value) : (uint32_t)value;

    if (leading_zeros) {
        uint8_t stop = neg ? 1u : 0u;
        for (int8_t pos = (int8_t)(SEG7_5641AS_DIGITS - 1u); pos >= (int8_t)stop; pos--) {
            local[pos] = SEG7_DIGIT_FONT[mag % 10u];
            mag /= 10u;
        }
        if (neg) {
            local[0] = SEG7_5641AS_BIT_G;
        }
    } else {
        int8_t pos = (int8_t)(SEG7_5641AS_DIGITS - 1u);
        do {
            local[pos--] = SEG7_DIGIT_FONT[mag % 10u];
            mag /= 10u;
        } while (mag > 0u && pos >= 0);

        if (neg && pos >= 0) {
            local[pos] = SEG7_5641AS_BIT_G;
        }
    }

    commit_buf(dev, local);
    return true;
}

bool seg7_5641as_show_float(seg7_5641as_t *dev, float value, uint8_t decimals) {
    static const float POW10[4] = {1.0f, 10.0f, 100.0f, 1000.0f};
    uint8_t local[SEG7_5641AS_DIGITS] = {0u, 0u, 0u, 0u};
    float scaled;
    int32_t scaled_int;
    bool neg;
    uint32_t mag;
    uint8_t min_digits;
    int8_t pos;

    if (dev == NULL || decimals > 3u) {
        if (dev != NULL) {
            write_dashes(dev);
        }
        return false;
    }

    scaled = value * POW10[decimals];
    /* Reject NaN, Inf, and values that round outside -999..9999 without <math.h>. */
    if (!(scaled > -999.5f && scaled < 9999.5f)) {
        write_dashes(dev);
        return false;
    }

    scaled_int = (scaled >= 0.0f) ? (int32_t)(scaled + 0.5f) : (int32_t)(scaled - 0.5f);
    if (scaled_int < -999 || scaled_int > 9999) {
        write_dashes(dev);
        return false;
    }
    if (scaled_int < 0 && decimals >= 3u) {
        write_dashes(dev);
        return false;
    }

    neg = scaled_int < 0;
    mag = neg ? (uint32_t)(-scaled_int) : (uint32_t)scaled_int;
    min_digits = (uint8_t)(decimals + 1u);
    pos = (int8_t)(SEG7_5641AS_DIGITS - 1u);

    for (uint8_t count = 0u; (count < min_digits || mag > 0u) && pos >= 0; count++) {
        local[pos--] = SEG7_DIGIT_FONT[mag % 10u];
        mag /= 10u;
    }

    if (neg && pos >= 0) {
        local[pos] = SEG7_5641AS_BIT_G;
    }
    if (decimals > 0u) {
        local[SEG7_5641AS_DIGITS - 1u - decimals] |= SEG7_5641AS_BIT_DP;
    }

    commit_buf(dev, local);
    return true;
}

void seg7_5641as_show_hex(seg7_5641as_t *dev, uint16_t value, bool leading_zeros) {
    uint8_t local[SEG7_5641AS_DIGITS] = {0u, 0u, 0u, 0u};

    if (dev == NULL) {
        return;
    }

    if (leading_zeros) {
        for (int8_t pos = (int8_t)(SEG7_5641AS_DIGITS - 1u); pos >= 0; pos--) {
            local[pos] = SEG7_HEX_FONT[value & 0x0Fu];
            value >>= 4u;
        }
    } else {
        int8_t pos = (int8_t)(SEG7_5641AS_DIGITS - 1u);
        do {
            local[pos--] = SEG7_HEX_FONT[value & 0x0Fu];
            value >>= 4u;
        } while (value > 0u && pos >= 0);
    }

    commit_buf(dev, local);
}

bool seg7_5641as_show_clock(seg7_5641as_t *dev, uint8_t left, uint8_t right, bool dot) {
    uint8_t local[SEG7_5641AS_DIGITS];

    if (dev == NULL) {
        return false;
    }
    if (left > 99u || right > 99u) {
        write_dashes(dev);
        return false;
    }

    local[0] = SEG7_DIGIT_FONT[left / 10u];
    local[1] = SEG7_DIGIT_FONT[left % 10u] | (dot ? SEG7_5641AS_BIT_DP : 0u);
    local[2] = SEG7_DIGIT_FONT[right / 10u];
    local[3] = SEG7_DIGIT_FONT[right % 10u];

    commit_buf(dev, local);
    return true;
}

void seg7_5641as_step(seg7_5641as_t *dev) {
    uint8_t d;
    uint8_t mask;

    if (dev == NULL) {
        return;
    }

    d = dev->active_digit & 0x03u;
    mask = dev->enabled ? dev->buf[d] : 0u;

    /* 1. Blank all digits first to prevent inter-digit ghosting */
    all_digits_off(dev);

    /* 2. Drive segment lines for the current digit */
    write_segments(dev, mask);

    /* 3. Enable the target digit only if enabled and at least one segment is lit */
    if (dev->enabled && mask != 0u) {
        write_gpio_safe(dev->digit[d], dev->digit_active_high);
    }

    /* 4. Advance round-robin index */
    dev->active_digit = (uint8_t)((d + 1u) & 0x03u);
}

bool seg7_5641as_poll(seg7_5641as_t *dev, uint32_t digit_us) {
    if (dev == NULL) {
        return false;
    }
    if (digit_us == 0u) {
        digit_us = SEG7_5641AS_DEFAULT_DIGIT_US;
    }

    if (dev->time.ticks_us != NULL) {
        uint64_t now_us = dev->time.ticks_us();
        if (!dev->poll_started) {
            dev->last_step_us = now_us;
            dev->poll_started = true;
            seg7_5641as_step(dev);
            return true;
        }
        if ((uint64_t)(now_us - dev->last_step_us) >= (uint64_t)digit_us) {
            dev->last_step_us = now_us;
            seg7_5641as_step(dev);
            return true;
        }
        return false;
    }

    if (dev->time.ticks_ms != NULL) {
        uint32_t digit_ms = (digit_us + 999u) / 1000u;
        uint32_t now_ms = dev->time.ticks_ms();
        if (digit_ms == 0u) {
            digit_ms = 1u;
        }
        if (!dev->poll_started) {
            dev->last_step_ms = now_ms;
            dev->poll_started = true;
            seg7_5641as_step(dev);
            return true;
        }
        if ((uint32_t)(now_ms - dev->last_step_ms) >= digit_ms) {
            dev->last_step_ms = now_ms;
            seg7_5641as_step(dev);
            return true;
        }
        return false;
    }

    return false;
}
