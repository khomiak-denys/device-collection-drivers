/*
 * mq3.c - Portable C99 driver for MQ-3 Alcohol Gas Sensor
 */
#include "mq3.h"
#include <math.h>

#define MQ3_AIR_RATIO_DEFAULT 60.0f
#define MQ3_REF_MG_L          0.4f
#define MQ3_CURVE_EXP        -1.43f
#define MQ3_PPM_PER_MG_L      500.0f
#define MQ3_BAC_RATIO         2.1f
#define MQ3_MAX_MG_L          10.0f

void mq3_init(mq3_t *dev, hal_adc_t adc, hal_time_t time_if,
              float vcc, float rl_kohm, float divider_ratio) {
    dev->adc = adc;
    dev->time = time_if;
    dev->vcc = (vcc > 0.5f) ? vcc : 5.0f;
    dev->rl_kohm = (rl_kohm > 0.0f) ? rl_kohm : 10.0f;
    dev->divider_ratio = (divider_ratio > 0.0f) ? divider_ratio : 1.0f;
    dev->air_ratio = MQ3_AIR_RATIO_DEFAULT;
    dev->samples = 32;
    dev->r0_kohm = 0.0f;
    dev->v_air = 0.0f;
}

float mq3_read_voltage(mq3_t *dev) {
    uint32_t sum_mv = 0;
    uint8_t n = dev->samples ? dev->samples : 1;
    for (uint8_t i = 0; i < n; ++i) {
        sum_mv += dev->adc.read_mv(dev->adc.ctx);
    }
    float v_adc = ((float)sum_mv / (float)n) * 0.001f;
    float v_ao = v_adc / dev->divider_ratio;
    if (v_ao >= dev->vcc - 0.005f) v_ao = dev->vcc - 0.005f;
    return v_ao;
}

static float voltage_to_rs(const mq3_t *dev, float v_rl) {
    if (v_rl <= 0.001f) return 1e6f;
    return ((dev->vcc / v_rl) - 1.0f) * dev->rl_kohm;
}

float mq3_calibrate_air(mq3_t *dev, uint8_t rounds, uint32_t delay_ms) {
    if (rounds == 0) rounds = 1;
    float v_sum = 0.0f;
    for (uint8_t i = 0; i < rounds; ++i) {
        v_sum += mq3_read_voltage(dev);
        if (delay_ms > 0) dev->time.delay_ms(delay_ms);
    }
    dev->v_air = v_sum / (float)rounds;
    dev->r0_kohm = voltage_to_rs(dev, dev->v_air) / dev->air_ratio;
    return dev->r0_kohm;
}

mq3_reading_t mq3_read_all(mq3_t *dev) {
    mq3_reading_t out;
    out.voltage = mq3_read_voltage(dev);
    out.rs_kohm = voltage_to_rs(dev, out.voltage);

    if (dev->r0_kohm <= 0.0f) {
        out.ratio = -1.0f;
        out.mg_l = 0.0f;
    } else {
        out.ratio = out.rs_kohm / dev->r0_kohm;
        if (out.ratio >= dev->air_ratio * 0.92f) {
            out.mg_l = 0.0f;
        } else if (out.ratio <= 0.0f) {
            out.mg_l = MQ3_MAX_MG_L;
        } else {
            float c = MQ3_REF_MG_L * powf(out.ratio, MQ3_CURVE_EXP);
            if (c < 0.0f) c = 0.0f;
            if (c > MQ3_MAX_MG_L) c = MQ3_MAX_MG_L;
            out.mg_l = c;
        }
    }

    out.ppm = out.mg_l * MQ3_PPM_PER_MG_L;
    out.promille = out.mg_l * MQ3_BAC_RATIO;

    if (out.mg_l < 0.05f)      out.level = MQ3_LEVEL_CLEAN;
    else if (out.mg_l < 0.15f) out.level = MQ3_LEVEL_TRACE;
    else if (out.mg_l < 0.40f) out.level = MQ3_LEVEL_WARN;
    else                       out.level = MQ3_LEVEL_HIGH;
    return out;
}

const char *mq3_level_str(mq3_level_t level) {
    switch (level) {
        case MQ3_LEVEL_CLEAN: return "CLEAN";
        case MQ3_LEVEL_TRACE: return "TRACE";
        case MQ3_LEVEL_WARN:  return "WARN";
        case MQ3_LEVEL_HIGH:  return "HIGH!";
        default:              return "?????";
    }
}
