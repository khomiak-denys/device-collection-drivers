# SSD1306 – 128x64 OLED (I2C)

Controller: Solomon Systech SSD1306. Interface: I2C, address `0x3C` (or `0x3D`). Logic supply 3.3 V.

## Wiring (ESP32-WROOM)
| SSD1306 | ESP32 |
| :--- | :--- |
| VCC | 3V3 |
| GND | GND |
| SCL | GPIO22 |
| SDA | GPIO21 |

STM32: connect to any `I2Cx` SCL/SDA pins (e.g. `I2C1` on `STM32F4DISC` is shared with the audio codec – prefer `I2C2`/`I2C3`).

## MicroPython – `esp32-micropython/ssd1306.py`
```python
from machine import I2C, Pin
from ssd1306 import SSD1306_I2C

i2c = I2C(0, scl=Pin(22), sda=Pin(21), freq=400_000)
oled = SSD1306_I2C(128, 64, i2c, addr=0x3C)
oled.fill(0)
oled.text("Hello", 0, 0, 1)
oled.text_scaled("12:34", 0, 20, scale=2)   # integer-scaled 8x8 font
oled.line(0, 63, 127, 40, 1)
oled.show()                                  # push buffer to the display
```
Drawing API = `framebuf.FrameBuffer` (`pixel`, `hline`, `vline`, `line`, `rect`, `fill_rect`, `blit`, `text`) + `text_scaled`, `contrast`, `invert`, `poweroff/poweron`. `SSD1306_SPI` is also available.

## Pure C – `stm32-pure-c/ssd1306.{h,c}`
```c
#include "stm32_hal_port.h"
#include "ssd1306.h"

static stm32_i2c_ctx_t i2c_ctx;
static ssd1306_t oled;               /* ~1 KB frame buffer inside the struct */

hal_i2c_t i2c = stm32_port_i2c(&i2c_ctx, &hi2c2, 100);
if (ssd1306_init(&oled, i2c, SSD1306_DEFAULT_ADDR, false)) {
    ssd1306_fill(&oled, 0);
    ssd1306_text(&oled, 0, 0, "Hello", 1);
    ssd1306_text_scaled(&oled, 0, 20, "12:34", 2, 1);
    ssd1306_show(&oled);
}
```
Built-in 5x7 font (ASCII 0x20..0x7E, 6 px advance). Colour: `1` = pixel on.

## Instructions for agents
- Both drivers must keep the same init sequence (display off → mux → charge pump `0x14` → display on) and the same 128x64 layout.
- Frame buffer is page-organised (`MONO_VLSB`): byte index = `x + (y/8)*128`, bit = `y & 7`. C buffer has a leading `0x40` control byte at index 0.
- Keep `show()` setting column range `0..127` and page range `0..7` before streaming data.
- Datasheet PDF goes to `datasheet/` (not provided yet); do not quote register values that are not already in the code.
- Do not add vendor headers to `ssd1306.c`; use `hal_i2c_t.write` only.
