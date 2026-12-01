# LCD1602 – 16x2 character LCD (HD44780/KS0066)

Used through a **PCF8574/PCF8574A I2C backpack** (default address `0x27`, alt `0x3F`). A direct 4-bit parallel class exists for MicroPython only.

## Wiring (ESP32-WROOM)
| Backpack | ESP32 |
| :--- | :--- |
| VCC | 5V (VIN) |
| GND | GND |
| SCL | GPIO22 |
| SDA | GPIO21 |

The backpack pulls SDA/SCL up to 5 V through its resistors – for permanent use add a 3.3 V↔5 V level shifter or remove the pull-ups. Adjust contrast with the blue potentiometer on the backpack. Use 100 kHz I2C.

## MicroPython – `esp32-micropython/lcd1602.py`
```python
from machine import I2C, Pin
from lcd1602 import LCD1602_I2C

i2c = I2C(0, scl=Pin(22), sda=Pin(21), freq=100_000)
lcd = LCD1602_I2C(i2c, addr=0x27, cols=16, rows=2, backlight=True)
lcd.write_line(0, "Hello")           # pads/truncates to 16 chars (no flicker)
lcd.write_line(1, "Time 12:34:56")
lcd.set_backlight(False)
```
Other methods: `clear()`, `home()`, `move_to(col,row)`, `putstr(text)`, `display_on/off()`. Direct GPIO variant: `LCD1602_Parallel(rs, en, d4, d5, d6, d7)` (R/W pin to GND).

## Pure C – `stm32-pure-c/lcd1602.{h,c}`
```c
#include "stm32_hal_port.h"
#include "lcd1602.h"

static stm32_i2c_ctx_t i2c_ctx;
static lcd1602_t lcd;

hal_i2c_t i2c = stm32_port_i2c(&i2c_ctx, &hi2c2, 100);
lcd1602_init(&lcd, i2c, stm32_port_time(), LCD1602_DEFAULT_ADDR, 16, 2, true);
lcd1602_write_line(&lcd, 0, "Hello");
lcd1602_write_line(&lcd, 1, "Time 12:34:56");
```
Requires `stm32_port_dwt_init()` (microsecond delays).

## Instructions for agents
- PCF8574 bit map is fixed: `P0=RS, P1=RW, P2=E, P3=BL, P4..P7=D4..D7`. Do not change without a different backpack.
- Init sequence: wait ≥50 ms → `0x03` ×3 (5 ms, 200 µs, 200 µs) → `0x02` → `0x28` → display off → clear → `0x06` → `0x0C`.
- Clear/Home need ≥2 ms; other commands ≥40 µs.
- Non-ASCII characters are replaced with `?` (HD44780 CGROM is not Unicode).
- Datasheet PDF goes to `datasheet/` (not provided yet).
