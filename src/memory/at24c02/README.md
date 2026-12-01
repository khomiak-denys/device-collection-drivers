# AT24C02 – 2 Kbit I2C EEPROM (256 bytes)

Page size 8 bytes, 7-bit address `0x50..0x57` (`0b1010 A2 A1 A0`), write cycle ≤5 ms (driver waits via ACK polling). Optional hardware **WP** pin: HIGH = write protected.

## Wiring
| AT24C02 | ESP32 / STM32 |
| :--- | :--- |
| VCC (pin 8) | 3V3 |
| GND (pin 4) | GND |
| SCL (pin 6) | I2C SCL |
| SDA (pin 5) | I2C SDA |
| A0/A1/A2 (1–3) | GND → address `0x50` |
| WP (pin 7) | GND (writes allowed) or a GPIO |

## MicroPython – `esp32-micropython/at24c02.py`
```python
from machine import I2C, Pin
from at24c02 import AT24C02

i2c = I2C(0, scl=Pin(22), sda=Pin(21), freq=100_000)
ee = AT24C02(i2c, a2=0, a1=0, a0=0)            # or addr=0x50, wp_pin=15
ee.update(0x00, "AT24C02_OK", verify=True)     # writes only if data differs
print(ee.read_str(0x00, 10))
```
Also: `read`, `write`, `write_byte`, `read_byte`, `erase_all`, `mem_addr(page, offset)`, `set_write_protect()`.

## Pure C – `stm32-pure-c/at24c02.{h,c}`
```c
#include "stm32_hal_port.h"
#include "at24c02.h"

static stm32_i2c_ctx_t i2c_ctx;
static at24c02_t ee;

at24c02_init(&ee, stm32_port_i2c(&i2c_ctx, &hi2c1, 100), stm32_port_time(),
             AT24C02_ADDR(0, 0, 0), NULL);               /* NULL = WP tied to GND */
const uint8_t msg[] = "AT24C02_OK";
uint8_t rx[10];
at24c02_write_verify(&ee, 0x00, msg, 10);
at24c02_read(&ee, 0x00, rx, 10);
```
Needs the `mem_read` and `is_ready` callbacks of `stm32_port_i2c` (already provided).

## Instructions for agents
- Writes **must** be split on 8-byte page boundaries (a write crossing a page wraps inside the page).
- Wait for the write cycle via ACK polling (`is_ready`) after every page.
- Bounds: `addr + len <= 256`; 1-byte word address.
- Prefer `update()` for config data to reduce wear (~1 M cycles).
- Same chip family as `memory/eeprom_24lc02`; keep their behaviour consistent. Datasheet PDF goes to `datasheet/` (not provided yet).
