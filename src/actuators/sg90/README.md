# SG90 – micro servo (0–180°)

Interface: one PWM signal, 50 Hz (20 ms period). Pulse width ≈ 500 µs → 0°, ≈ 1450 µs → 90°, ≈ 2400 µs → 180°.

## Wiring (ESP32-WROOM)
| SG90 wire | ESP32 |
| :--- | :--- |
| Brown (GND) | GND |
| Red (VCC) | 5V (VIN) |
| Orange/Yellow (SIGNAL) | GPIO13 |

3.3 V logic is enough for the signal line. A blocked servo can draw >500 mA – avoid stalling it on USB power.

## MicroPython – `esp32-micropython/sg90.py`
```python
from sg90 import SG90

servo = SG90(pin=13)
servo.write_angle(90)
servo.move_smooth(0, step_deg=2, step_delay_ms=15)
servo.release()          # stop pulses: no holding buzz
```
Also: `write_us()`, `center()`, `deinit()`, `move_smooth(..., on_step=cb)`.

## Pure C – `stm32-pure-c/sg90.{h,c}`
CubeMX: PWM timer with **1 MHz tick** (`Prescaler = TimerClock_MHz − 1`) and **`ARR = 19999`** (50 Hz). On `STM32F4DISC`: APB1 timers (TIM2–5) `PSC=83`, APB2 timers `PSC=167`.
```c
#include "stm32_hal_port.h"
#include "sg90.h"

static stm32_pwm_ctx_t pwm_ctx;
static sg90_t servo;

sg90_init(&servo, stm32_port_pwm(&pwm_ctx, &htim3, TIM_CHANNEL_1),
          stm32_port_time(), 500, 2400);
sg90_write_angle(&servo, 90.0f);
sg90_move_smooth(&servo, 0.0f, 2.0f, 15, NULL, NULL);
sg90_release(&servo);
```

## Instructions for agents
- Pulse limits (`min_us=500`, `max_us=2400`) are per-unit; expose them as parameters, don't hard-code elsewhere.
- `set_pulse_us(0)` means "output off" in the C HAL contract.
- `move_smooth` must clamp targets to 0–180° and handle first call (unknown position) by jumping directly.
- Datasheet PDF goes to `datasheet/` (not provided yet).
