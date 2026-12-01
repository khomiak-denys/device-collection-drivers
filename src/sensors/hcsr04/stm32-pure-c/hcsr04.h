/*
 * hcsr04.h - Portable C99 driver for HC-SR04 Ultrasonic Distance Sensor
 */
#ifndef HCSR04_H
#define HCSR04_H

#include <stdbool.h>
#include <stdint.h>
#include "hal_if.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    hal_gpio_t trig;
    hal_gpio_t echo;
    hal_time_t time;
    uint32_t timeout_us;
    float us_per_cm;
    uint32_t last_ping_ms;
} hcsr04_t;

void hcsr04_init(hcsr04_t *dev, hal_gpio_t trig, hal_gpio_t echo,
                 hal_time_t time_if, uint32_t timeout_us);
void hcsr04_set_temperature(hcsr04_t *dev, float temp_c);
uint32_t hcsr04_measure_pulse_us(hcsr04_t *dev, uint32_t min_interval_ms);
bool hcsr04_distance_cm(hcsr04_t *dev, float *out_cm, bool clamp);
bool hcsr04_distance_filtered_cm(hcsr04_t *dev, uint8_t samples, float *out_cm);

#ifdef __cplusplus
}
#endif

#endif /* HCSR04_H */
