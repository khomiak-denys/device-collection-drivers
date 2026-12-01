/*
 * sg90.h - Portable C99 driver for TowerPro SG90 micro servo (50 Hz PWM)
 */
#ifndef SG90_H
#define SG90_H

#include <stdbool.h>
#include <stdint.h>
#include "hal_if.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*sg90_step_cb_t)(float angle, uint32_t pulse_us, void *user_ctx);

typedef struct {
    hal_pwm_t pwm;
    hal_time_t time;
    uint32_t min_us;
    uint32_t max_us;
    float min_angle;
    float max_angle;
    float angle;
    uint32_t pulse_us;
    bool initialized_pos;
} sg90_t;

void sg90_init(sg90_t *dev, hal_pwm_t pwm, hal_time_t time_if, uint32_t min_us, uint32_t max_us);
void sg90_write_us(sg90_t *dev, uint32_t pulse_us);
float sg90_write_angle(sg90_t *dev, float angle);
float sg90_center(sg90_t *dev);
void sg90_move_smooth(sg90_t *dev, float target_angle, float step_deg,
                      uint32_t step_delay_ms, sg90_step_cb_t cb, void *user_ctx);
void sg90_release(sg90_t *dev);

#ifdef __cplusplus
}
#endif

#endif /* SG90_H */
