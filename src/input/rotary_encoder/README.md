# KY-040 – rotary encoder with push button

Incremental quadrature encoder (Gray code on CLK/DT) + push button SW (active LOW). Module has 10 kΩ pull-ups to the `+` pin.

## Wiring (ESP32-WROOM)
| KY-040 | ESP32 |
| :--- | :--- |
| + | 3V3 (so signals stay 3.3 V) |
| GND | GND |
| CLK | GPIO25 |
| DT | GPIO26 |
| SW | GPIO27 |

## MicroPython – `esp32-micropython/rotary_encoder.py`
```python
import time
from rotary_encoder import RotaryEncoder

enc = RotaryEncoder(25, 26, sw_pin=27, steps_per_detent=2)   # IRQ-driven
angle = 90
while True:
    angle = max(0, min(180, angle + enc.read_delta() * 5))   # clicks since last call
    ev = enc.poll_button(debounce_ms=40, long_press_ms=700)  # 'short' | 'long' | None
    if ev == "short": print("click")
    time.sleep_ms(10)
```
Options: `min_val`, `max_val`, `initial_val`, `reverse`; property `value`; `deinit()`.

## Pure C – `stm32-pure-c/rotary_encoder.{h,c}`
Configure CLK and DT as **EXTI on both edges** (pull-up), SW as input pull-up.
```c
#include "stm32_hal_port.h"
#include "rotary_encoder.h"

static stm32_gpio_ctx_t clk_ctx, dt_ctx, sw_ctx;
static rotary_encoder_t enc;

hal_gpio_t sw = stm32_port_gpio(&sw_ctx, GPIOB, GPIO_PIN_2);
rotary_init(&enc, stm32_port_gpio(&clk_ctx, GPIOB, GPIO_PIN_0),
            stm32_port_gpio(&dt_ctx, GPIOB, GPIO_PIN_1), &sw,
            stm32_port_time(), 2, false);

void HAL_GPIO_EXTI_Callback(uint16_t pin) {
    if (pin == GPIO_PIN_0 || pin == GPIO_PIN_1) rotary_on_edge(&enc);
}

/* main loop */
int32_t d = rotary_read_delta(&enc);
rotary_btn_event_t ev = rotary_poll_button(&enc, 40, 700);   /* ENC_BTN_SHORT / ENC_BTN_LONG */
```

## Instructions for agents
- Decoding uses a 16-entry Gray-code transition table; bounce cancels (+1/−1). Don't replace it with edge-only logic.
- `steps_per_detent` is 2 for most KY-040 (try 4 if one click gives two counts); `reverse` flips direction.
- `rotary_on_edge` must stay ISR-safe (no blocking calls, no printf).
- Datasheet PDF goes to `datasheet/` (not provided yet).
