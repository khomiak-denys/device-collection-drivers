# HC-SR04 – ultrasonic distance sensor

Range 2–400 cm. Interface: two GPIOs – **TRIG** (10 µs HIGH pulse) and **ECHO** (HIGH time = round-trip time). Distance `cm = pulse_us / 58.3` (343 m/s). Wait ≥60 ms between measurements.

## Wiring (ESP32-WROOM)
| HC-SR04 | ESP32 |
| :--- | :--- |
| VCC | 5V (VIN) – or 3V3 for 3.3 V-compatible modules (HC-SR04P / newer clones) |
| GND | GND |
| TRIG | GPIO18 |
| ECHO | GPIO19 |

> **ECHO outputs 5 V when VCC=5 V.** ESP32 pins are not 5 V tolerant: use a divider (1 kΩ + 2 kΩ) or power the module from 3V3. On STM32 use an `FT` (5 V-tolerant) pin.

## MicroPython – `esp32-micropython/hcsr04.py`
```python
from hcsr04 import HCSR04

sonar = HCSR04(trigger_pin=18, echo_pin=19)
d = sonar.distance_cm(clamp=True)           # float or None
m = sonar.distance_filtered_cm(samples=5)   # median, rejects false echoes
print("No echo" if m is None else "{:.1f} cm".format(m))
```
Also: `distance_mm()`, `measure_pulse_us()`, `set_temperature(temp_c)`.

## Pure C – `stm32-pure-c/hcsr04.{h,c}`
```c
#include "stm32_hal_port.h"
#include "hcsr04.h"

static stm32_gpio_ctx_t trig_ctx, echo_ctx;
static hcsr04_t sonar;

hcsr04_init(&sonar,
            stm32_port_gpio(&trig_ctx, GPIOA, GPIO_PIN_1),   /* output push-pull */
            stm32_port_gpio(&echo_ctx, GPIOA, GPIO_PIN_2),   /* input */
            stm32_port_time(), 30000);

float cm;
if (hcsr04_distance_filtered_cm(&sonar, 5, &cm)) { /* use cm */ }
```
Uses `ticks_us()` busy-wait with timeout (default 30 ms ≈ 5 m). Needs `stm32_port_dwt_init()`.

## Instructions for agents
- Timeouts return "no reading" (`None` / `false`); never block forever.
- Valid range is clamped to 2–400 cm in filtered/clamped reads.
- Keep ≥60 ms spacing logic in both drivers.
- Preserve the 5 V ECHO warning. Datasheet PDF goes to `datasheet/` (not provided yet).
