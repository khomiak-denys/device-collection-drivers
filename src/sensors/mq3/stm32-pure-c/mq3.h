/*
 * mq3.h - Portable C99 driver for MQ-3 Alcohol Gas Sensor
 */
#ifndef MQ3_H
#define MQ3_H

#include <stdbool.h>
#include <stdint.h>
#include "hal_if.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MQ3_LEVEL_CLEAN = 0,
    MQ3_LEVEL_TRACE,
    MQ3_LEVEL_WARN,
    MQ3_LEVEL_HIGH,
} mq3_level_t;

typedef struct {
    float voltage;
    float rs_kohm;
    float ratio;
    float mg_l;
    float ppm;
    float promille;
    mq3_level_t level;
} mq3_reading_t;

typedef struct {
    hal_adc_t adc;
    hal_time_t time;
    float vcc;
    float rl_kohm;
    float divider_ratio;
    float air_ratio;
    uint8_t samples;
    float r0_kohm;
    float v_air;
} mq3_t;

void mq3_init(mq3_t *dev, hal_adc_t adc, hal_time_t time_if,
              float vcc, float rl_kohm, float divider_ratio);
float mq3_read_voltage(mq3_t *dev);
float mq3_calibrate_air(mq3_t *dev, uint8_t rounds, uint32_t delay_ms);
mq3_reading_t mq3_read_all(mq3_t *dev);
const char *mq3_level_str(mq3_level_t level);

#ifdef __cplusplus
}
#endif

#endif /* MQ3_H */
