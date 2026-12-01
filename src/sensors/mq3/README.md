# MQ-3 – alcohol gas sensor

Semiconductor (SnO2) sensor with heater (5 V, ~150–180 mA). Interface: **analog AO** (ADC) + optional digital DO (comparator, active LOW).

Model (Hanwei datasheet): `Rs = (Vc / V_RL − 1) · RL`, clean-air ratio `Rs/R0 ≈ 60`, `C[mg/L] ≈ 0.4 · (Rs/R0)^(−1.43)`, `0.4 mg/L ≈ 200 ppm`. `R0` is obtained by calibrating in clean air after warm-up. Promille is only a rough estimate (`mg/L × 2.1`).

## Wiring (ESP32-WROOM)
| MQ-3 module | ESP32 |
| :--- | :--- |
| VCC | 5V (VIN) – heater needs 5 V |
| GND | GND |
| AO | GPIO34 (ADC1) – via 1 kΩ + 2 kΩ divider if AO can exceed 3.3 V |
| DO | optional GPIO (also needs level protection) |

Set `divider_ratio` to the real divider ratio (`2/3` for 1 kΩ + 2 kΩ, `1.0` if direct). Warm up the sensor (≥20 s, ideally minutes) before calibrating. Keep away from silicone vapours and liquids.

## MicroPython – `esp32-micropython/mq3.py`
```python
import time
from mq3 import MQ3

sensor = MQ3(ao_pin=34, vcc=5.0, rl_kohm=10.0, divider_ratio=1.0)
time.sleep(20)                      # warm-up
sensor.calibrate_air()              # clean air!
while True:
    d = sensor.read_all()           # dict: voltage, rs_kohm, ratio, mg_l, ppm, promille, level
    print(d["mg_l"], d["level"])    # level: CLEAN / TRACE / WARN / HIGH!
    time.sleep_ms(300)
```

## Pure C – `stm32-pure-c/mq3.{h,c}`
```c
#include "stm32_hal_port.h"
#include "mq3.h"

static stm32_adc_ctx_t adc_ctx;
static mq3_t mq3;

mq3_init(&mq3, stm32_port_adc(&adc_ctx, &hadc1, 3300), stm32_port_time(),
         5.0f, 10.0f, 1.0f);
HAL_Delay(20000);                              /* warm-up */
mq3_calibrate_air(&mq3, 20, 80);
mq3_reading_t r = mq3_read_all(&mq3);          /* r.mg_l, r.ppm, r.level */
const char *txt = mq3_level_str(r.level);
```
Links with `-lm` (`powf`). Configure the ADC channel/pin in CubeMX (single conversion, software trigger).

## Instructions for agents
- ADC input must never exceed 3.3 V on ESP32/STM32. Keep the `divider_ratio` correction in both drivers.
- On ESP32 use ADC1 pins (32–39) – ADC2 conflicts with Wi-Fi.
- Level thresholds: CLEAN <0.05, TRACE <0.15, WARN <0.40, HIGH ≥0.40 mg/L – keep identical in Python and C.
- Results are indicative, not a certified breathalyzer. Datasheets go to `datasheet/` (not provided yet).
