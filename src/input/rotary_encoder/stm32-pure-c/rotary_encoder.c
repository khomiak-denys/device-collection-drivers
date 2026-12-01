/*
 * rotary_encoder.c - Portable C99 quadrature driver for KY-040 Rotary Encoder
 */
#include "rotary_encoder.h"

static const int8_t TRANSITIONS[16] = {
    0,  1, -1,  0,
   -1,  0,  0,  1,
    1,  0,  0, -1,
    0, -1,  1,  0,
};

void rotary_init(rotary_encoder_t *dev, hal_gpio_t clk, hal_gpio_t dt,
                 const hal_gpio_t *sw_opt, hal_time_t time_if,
                 int8_t steps_per_detent, bool reverse) {
    dev->clk = clk;
    dev->dt = dt;
    dev->time = time_if;
    if (sw_opt && sw_opt->read) {
        dev->sw = *sw_opt;
        dev->has_sw = true;
    } else {
        dev->sw.ctx = NULL;
        dev->sw.read = NULL;
        dev->sw.write = NULL;
        dev->has_sw = false;
    }

    dev->steps_per_detent = (steps_per_detent > 0) ? steps_per_detent : 2;
    dev->direction = reverse ? -1 : 1;
    dev->state = (uint8_t)(((dev->clk.read(dev->clk.ctx) ? 1u : 0u) << 1) |
                           (dev->dt.read(dev->dt.ctx) ? 1u : 0u));
    dev->sub_steps = 0;
    dev->value = 0;
    dev->delta_acc = 0;
    dev->btn_pressed = false;
    dev->btn_long_fired = false;
    dev->btn_press_ms = 0;
}

void rotary_on_edge(rotary_encoder_t *dev) {
    uint8_t curr = (uint8_t)(((dev->clk.read(dev->clk.ctx) ? 1u : 0u) << 1) |
                             (dev->dt.read(dev->dt.ctx) ? 1u : 0u));
    int8_t step = TRANSITIONS[(dev->state << 2) | curr];
    dev->state = curr;
    if (step == 0) return;

    dev->sub_steps = (int8_t)(dev->sub_steps + step * dev->direction);
    if (dev->sub_steps >= dev->steps_per_detent) {
        dev->sub_steps = (int8_t)(dev->sub_steps - dev->steps_per_detent);
        dev->value++;
        dev->delta_acc++;
    } else if (dev->sub_steps <= -dev->steps_per_detent) {
        dev->sub_steps = (int8_t)(dev->sub_steps + dev->steps_per_detent);
        dev->value--;
        dev->delta_acc--;
    }
}

int32_t rotary_read_delta(rotary_encoder_t *dev) {
    int32_t d = dev->delta_acc;
    dev->delta_acc -= d;
    return d;
}

int32_t rotary_get_value(const rotary_encoder_t *dev) { return dev->value; }

void rotary_set_value(rotary_encoder_t *dev, int32_t val) {
    dev->value = val;
    dev->sub_steps = 0;
    dev->delta_acc = 0;
}

rotary_btn_event_t rotary_poll_button(rotary_encoder_t *dev,
                                      uint32_t debounce_ms,
                                      uint32_t long_press_ms) {
    if (!dev->has_sw) return ENC_BTN_NONE;

    uint32_t now = dev->time.ticks_ms();
    bool pressed = !dev->sw.read(dev->sw.ctx);

    if (pressed && !dev->btn_pressed) {
        dev->btn_pressed = true;
        dev->btn_press_ms = now;
        dev->btn_long_fired = false;
        return ENC_BTN_NONE;
    }

    if (pressed && dev->btn_pressed) {
        if (!dev->btn_long_fired && (now - dev->btn_press_ms) >= long_press_ms) {
            dev->btn_long_fired = true;
            return ENC_BTN_LONG;
        }
        return ENC_BTN_NONE;
    }

    if (!pressed && dev->btn_pressed) {
        uint32_t held = now - dev->btn_press_ms;
        bool was_long = dev->btn_long_fired;
        dev->btn_pressed = false;
        dev->btn_long_fired = false;
        if (!was_long && held >= debounce_ms) return ENC_BTN_SHORT;
    }
    return ENC_BTN_NONE;
}
