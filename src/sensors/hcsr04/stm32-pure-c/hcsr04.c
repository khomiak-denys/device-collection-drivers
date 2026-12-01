/*
 * hcsr04.c - Portable C99 driver for HC-SR04 Ultrasonic Distance Sensor
 */
#include "hcsr04.h"

#define HCSR04_MIN_CM             2.0f
#define HCSR04_MAX_CM             400.0f
#define HCSR04_MAX_FILTER_SAMPLES 15

void hcsr04_init(hcsr04_t *dev, hal_gpio_t trig, hal_gpio_t echo,
                 hal_time_t time_if, uint32_t timeout_us) {
    dev->trig = trig;
    dev->echo = echo;
    dev->time = time_if;
    dev->timeout_us = timeout_us ? timeout_us : 30000u;
    dev->us_per_cm = 20000.0f / 343.0f;
    dev->last_ping_ms = 0;
    dev->trig.write(dev->trig.ctx, false);
}

void hcsr04_set_temperature(hcsr04_t *dev, float temp_c) {
    dev->us_per_cm = 20000.0f / (331.3f + 0.606f * temp_c);
}

uint32_t hcsr04_measure_pulse_us(hcsr04_t *dev, uint32_t min_interval_ms) {
    if (min_interval_ms > 0 && dev->last_ping_ms != 0) {
        uint32_t elapsed = dev->time.ticks_ms() - dev->last_ping_ms;
        if (elapsed < min_interval_ms) {
            dev->time.delay_ms(min_interval_ms - elapsed);
        }
    }

    dev->trig.write(dev->trig.ctx, false);
    dev->time.delay_us(5);
    dev->trig.write(dev->trig.ctx, true);
    dev->time.delay_us(10);
    dev->trig.write(dev->trig.ctx, false);

    uint64_t wait_start = dev->time.ticks_us();
    while (!dev->echo.read(dev->echo.ctx)) {
        if ((dev->time.ticks_us() - wait_start) > dev->timeout_us) {
            dev->last_ping_ms = dev->time.ticks_ms();
            return 0;
        }
    }

    uint64_t pulse_start = dev->time.ticks_us();
    while (dev->echo.read(dev->echo.ctx)) {
        if ((dev->time.ticks_us() - pulse_start) > dev->timeout_us) {
            dev->last_ping_ms = dev->time.ticks_ms();
            return 0;
        }
    }

    uint64_t pulse_us = dev->time.ticks_us() - pulse_start;
    dev->last_ping_ms = dev->time.ticks_ms();
    return (uint32_t)pulse_us;
}

bool hcsr04_distance_cm(hcsr04_t *dev, float *out_cm, bool clamp) {
    uint32_t pulse_us = hcsr04_measure_pulse_us(dev, 60);
    if (pulse_us == 0) return false;
    float dist = (float)pulse_us / dev->us_per_cm;
    if (clamp && (dist < HCSR04_MIN_CM || dist > HCSR04_MAX_CM)) return false;
    *out_cm = dist;
    return true;
}

bool hcsr04_distance_filtered_cm(hcsr04_t *dev, uint8_t samples, float *out_cm) {
    if (samples == 0) samples = 1;
    if (samples > HCSR04_MAX_FILTER_SAMPLES) samples = HCSR04_MAX_FILTER_SAMPLES;

    float vals[HCSR04_MAX_FILTER_SAMPLES];
    uint8_t count = 0;

    for (uint8_t i = 0; i < samples; ++i) {
        float d = 0.0f;
        if (hcsr04_distance_cm(dev, &d, true)) {
            uint8_t j = count;
            while (j > 0 && vals[j - 1] > d) {
                vals[j] = vals[j - 1];
                --j;
            }
            vals[j] = d;
            ++count;
        }
    }
    if (count == 0) return false;
    *out_cm = (count & 1u) ? vals[count / 2u] : 0.5f * (vals[count / 2u - 1u] + vals[count / 2u]);
    return true;
}
