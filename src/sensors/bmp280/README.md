# BMP280 – Digital Barometric Pressure & Temperature Sensor

Bosch Sensortec **BMP280** (`datasheet/BMP280.PDF`, Rev. 1.19): pressure `300..1100 hPa` (±1 hPa typ), temperature `-40..+85 °C` (±0.5 °C @ 25 °C).

- **I2C addresses**: `0x76` (`SDO = GND`, default) or `0x77` (`SDO = VDDIO`), `CSB` tied to `VDDIO` (`BMP280.PDF` Sections 5.1–5.2, pp. 28–29).
- **Chip ID**: `0x58` at register `0xD0`.
- **Supply**: `VDD = 1.71..3.6 V`, `VDDIO = 1.2..3.6 V`.

> [!WARNING]
> **BMP280 and ESP32-C3 are strictly 3.3 V devices (NOT 5 V tolerant).** Power from `3V3` only — never connect `VCC` to `5V` (absolute max `4.25 V`, Table 3, p. 9).

## Wiring (ESP32-C3 Mini, shared I2C with SSD1306)

| BMP280 Pin | Signal | ESP32-C3 Mini GPIO | Notes |
| :--- | :--- | :--- | :--- |
| `VCC` | Power (`3.3 V`) | `3V3` | Never 5 V |
| `GND` | Ground | `GND` | |
| `SDA` | I2C Data | `GPIO6` | Shared with SSD1306 |
| `SCL` | I2C Clock | `GPIO7` | Shared with SSD1306 |
| `CSB` | Interface select | `3V3` (usually pulled up on module) | Must be HIGH at POR for I2C |
| `SDO` | Address LSB | `GND` (`0x76`) / `3V3` (`0x77`) | Usually pulled down on module (`0x76`) |

## MicroPython – `esp32-micropython/bmp280.py`

```python
import time
from machine import I2C, Pin
from bmp280 import BMP280

i2c = I2C(0, sda=Pin(6), scl=Pin(7), freq=400_000)
bmp = BMP280(i2c, addr=0x76)

while True:
    d = bmp.read_all()  # temp_c, pressure_pa, pressure_hpa, pressure_mmhg, altitude_m
    print(d["temp_c"], "C", d["pressure_hpa"], "hPa")
    time.sleep(1)
```

## Pure C – `stm32-pure-c/bmp280.{h,c}`

```c
#include "stm32_hal_port.h"
#include "bmp280.h"

static stm32_i2c_ctx_t i2c_ctx;
static bmp280_t bmp;

hal_i2c_t i2c = stm32_port_i2c(&i2c_ctx, &hi2c1, 100);
if (bmp280_init(&bmp, i2c, stm32_port_time(), BMP280_ADDR_LOW)) {
    bmp280_reading_t r;
    if (bmp280_read(&bmp, &r)) {
        /* r.temp_c, r.pressure_hpa, r.pressure_mmhg */
    }
}
```

## Instructions for agents
- Always read `0x88..0x9F` (24 bytes) as 12 little-endian words (`dig_T1`, `dig_P1` unsigned; rest signed) and burst-read `0xF7..0xFC` (6 bytes) for data shadowing consistency (`BMP280.PDF` Sections 3.9–3.11.2, pp. 19–21).
- Enter `MODE_SLEEP` before writing `0xF5` (`config`), as writes to `config` in normal mode may be ignored (Section 4.3.5, p. 26).
- Keep Bosch Section 3.11.3 32-bit T + 64-bit P compensation identical in C and Python (`UT=519888, UP=415148` sample vector on p. 23 -> `25.08 °C`, `100653.27 Pa`).
- Do not add vendor headers to `bmp280.c`; use `hal_i2c_t` and `hal_time_t` from `hal_if.h` only.
- Datasheet PDF is stored at `datasheet/BMP280.PDF`.
