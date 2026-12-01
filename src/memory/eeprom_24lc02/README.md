# 24LC02B – 2 Kbit I2C EEPROM (256 bytes)

Page size 8 bytes, 7-bit address `0x50` (`0xA0` in STM32 HAL 8-bit notation), write cycle ≤5 ms. The C read path is ported from the Lab 5 STM32 project (`HAL_I2C_Mem_Read`, 8-bit memory address, I2C bus reset on timeout/busy).

## Wiring
| 24LC02B | ESP32 / STM32 |
| :--- | :--- |
| VCC | 3V3 |
| GND | GND |
| SCL / SDA | I2C SCL / SDA |
| A0/A1/A2 | GND (`0x50`) |
| WP | GND (writes allowed) |

## MicroPython – `esp32-micropython/eeprom_24lc02.py`
```python
from machine import I2C, Pin
from eeprom_24lc02 import EEPROM24LC02

i2c = I2C(0, scl=Pin(22), sda=Pin(21), freq=100_000)
ee = EEPROM24LC02(i2c)                          # addr=0x50
ee.update(ee.mem_addr(0, 0), "HELLO_EEPROM")    # page 0, offset 0
print(ee.read_str(0, 12))
```
Also: `read`, `read_into`, `write`, `write_byte`, `write_str`, `erase_all`, `is_ready`, `wait_ready`.

## Pure C – `stm32-pure-c/eeprom_24lc02.{h,c}`
```c
#include "stm32_hal_port.h"
#include "eeprom_24lc02.h"

static stm32_i2c_ctx_t i2c_ctx;
static eeprom_24lc02_t ee;

eeprom_24lc02_init(&ee, stm32_port_i2c(&i2c_ctx, &hi2c1, 100), stm32_port_time(),
                   EEPROM_24LC02_DEFAULT_ADDR);
const uint8_t tx[] = "HELLO_STM32";
uint8_t rx[11];
eeprom_24lc02_update(&ee, EEPROM_24LC02_MEM_ADDR(0, 0), tx, 11);
eeprom_24lc02_read(&ee, 0, rx, 11);
```

## Instructions for agents
- Same rules as `memory/at24c02`: split writes on 8-byte pages, ACK-poll after each page, bounds `addr + len <= 256`.
- Keep the I2C bus-recovery behaviour (`recover` callback → peripheral reset + re-init) used by the original Lab 5 code.
- Datasheet PDF goes to `datasheet/` (not provided yet).
