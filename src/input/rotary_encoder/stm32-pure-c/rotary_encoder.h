/*
 * rotary_encoder.h - Portable C99 quadrature driver for KY-040 Rotary Encoder
 */
#ifndef ROTARY_ENCODER_H
#define ROTARY_ENCODER_H

#include <stdbool.h>
#include <stdint.h>
#include "hal_if.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    ENC_BTN_NONE = 0,
    ENC_BTN_SHORT,
    ENC_BTN_LONG,
} rotary_btn_event_t;

typedef struct {
    hal_gpio_t clk;
    hal_gpio_t dt;
    hal_gpio_t sw;
    bool has_sw;
    hal_time_t time;

    int8_t steps_per_detent;
    int8_t direction;
    volatile uint8_t state;
    volatile int8_t sub_steps;
    volatile int32_t value;
    volatile int32_t delta_acc;

    bool btn_pressed;
    bool btn_long_fired;
    uint32_t btn_press_ms;
} rotary_encoder_t;

void rotary_init(rotary_encoder_t *dev, hal_gpio_t clk, hal_gpio_t dt,
                 const hal_gpio_t *sw_opt, hal_time_t time_if,
                 int8_t steps_per_detent, bool reverse);
void rotary_on_edge(rotary_encoder_t *dev);
int32_t rotary_read_delta(rotary_encoder_t *dev);
int32_t rotary_get_value(const rotary_encoder_t *dev);
void rotary_set_value(rotary_encoder_t *dev, int32_t val);
rotary_btn_event_t rotary_poll_button(rotary_encoder_t *dev,
                                      uint32_t debounce_ms,
                                      uint32_t long_press_ms);

#ifdef __cplusplus
}
#endif

#endif /* ROTARY_ENCODER_H */
