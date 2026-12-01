/*
 * sg90.c - Portable C99 driver for TowerPro SG90 micro servo (50 Hz PWM)
 */
#include "sg90.h"

void sg90_init(sg90_t *dev, hal_pwm_t pwm, hal_time_t time_if, uint32_t min_us, uint32_t max_us) {
    dev->pwm = pwm;
    dev->time = time_if;
    dev->min_us = min_us ? min_us : 500u;
    dev->max_us = max_us ? max_us : 2400u;
    dev->min_angle = 0.0f;
    dev->max_angle = 180.0f;
    dev->angle = 90.0f;
    dev->pulse_us = 0;
    dev->initialized_pos = false;
}

void sg90_write_us(sg90_t *dev, uint32_t pulse_us) {
    if (pulse_us == 0) {
        dev->pulse_us = 0;
        dev->pwm.set_pulse_us(dev->pwm.ctx, 0);
        return;
    }
    if (pulse_us < dev->min_us) pulse_us = dev->min_us;
    if (pulse_us > dev->max_us) pulse_us = dev->max_us;
    dev->pulse_us = pulse_us;
    dev->pwm.set_pulse_us(dev->pwm.ctx, pulse_us);
}

float sg90_write_angle(sg90_t *dev, float angle) {
    if (angle < dev->min_angle) angle = dev->min_angle;
    if (angle > dev->max_angle) angle = dev->max_angle;
    float ratio = (angle - dev->min_angle) / (dev->max_angle - dev->min_angle);
    uint32_t us = (uint32_t)((float)dev->min_us + ratio * (float)(dev->max_us - dev->min_us) + 0.5f);
    dev->angle = angle;
    dev->initialized_pos = true;
    sg90_write_us(dev, us);
    return dev->angle;
}

float sg90_center(sg90_t *dev) {
    return sg90_write_angle(dev, 0.5f * (dev->min_angle + dev->max_angle));
}

void sg90_move_smooth(sg90_t *dev, float target_angle, float step_deg,
                      uint32_t step_delay_ms, sg90_step_cb_t cb, void *user_ctx) {
    if (target_angle < dev->min_angle) target_angle = dev->min_angle;
    if (target_angle > dev->max_angle) target_angle = dev->max_angle;

    if (!dev->initialized_pos) {
        sg90_write_angle(dev, target_angle);
        if (cb) cb(dev->angle, dev->pulse_us, user_ctx);
        return;
    }

    if (step_deg <= 0.0f) step_deg = 1.0f;
    float current = dev->angle;
    float dir = (target_angle >= current) ? 1.0f : -1.0f;

    while ((dir > 0.0f && (target_angle - current) > step_deg) ||
           (dir < 0.0f && (current - target_angle) > step_deg)) {
        current += dir * step_deg;
        sg90_write_angle(dev, current);
        if (cb) cb(dev->angle, dev->pulse_us, user_ctx);
        if (step_delay_ms > 0) dev->time.delay_ms(step_delay_ms);
    }

    sg90_write_angle(dev, target_angle);
    if (cb) cb(dev->angle, dev->pulse_us, user_ctx);
}

void sg90_release(sg90_t *dev) {
    sg90_write_us(dev, 0);
}
