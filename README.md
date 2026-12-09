# Embedded Peripheral Drivers

Ready-to-use drivers for common peripherals, in two flavours:

- **`esp32-micropython/`** – MicroPython (ESP32-WROOM tested), single-file drivers.
- **`stm32-pure-c/`** – portable C99 drivers (no vendor headers in the driver itself) + STM32Cube HAL port (tested for Cortex-M4F, `STM32F4DISC`).
- **`datasheet/`** – place for the device PDF datasheets (add your own).

## Repository layout

```text
.
├── src/
│   ├── common/stm32-pure-c/       # hal_if.h (HAL callbacks) + stm32_hal_port.{h,c}
│   ├── displays/
│   │   ├── ssd1306/               # 128x64 OLED (I2C)
│   │   ├── lcd1602/               # 16x2 character LCD (PCF8574 I2C backpack)
│   │   └── seg7_5641as/           # 5641AS 4-digit 7-segment LED display (CC)
│   ├── sensors/
│   │   ├── hcsr04/                # ultrasonic distance sensor
│   │   ├── mq3/                   # alcohol gas sensor (analog)
│   │   └── bmp280/                # Bosch BMP280 pressure & temperature sensor (I2C)
│   ├── actuators/
│   │   └── sg90/                  # micro servo (50 Hz PWM)
│   ├── input/
│   │   └── rotary_encoder/        # KY-040 quadrature encoder + button
│   ├── memory/
│   │   ├── at24c02/               # AT24C02 EEPROM (A2/A1/A0, WP pin)
│   │   └── eeprom_24lc02/         # 24LC02B EEPROM
│   └── rfid/
│       └── mfrc522/               # MFRC522 (RC522) 13.56 MHz RFID/NFC reader (SPI)
├── .github/CODEOWNERS
├── AGENTS.md                      # rules for AI agents working in this repo
├── CONTRIBUTING.md
├── LICENSE
└── README.md
```

Every device folder has the same shape:

```text
<device>/
├── README.md              # wiring, usage examples (MicroPython + C), agent instructions
├── esp32-micropython/     # <device>.py
├── stm32-pure-c/          # <device>.h + <device>.c
└── datasheet/             # PDF datasheets (.gitkeep until added)
```

## Devices

| Category | Device | Interface | Docs |
| :--- | :--- | :--- | :--- |
| displays | SSD1306 OLED 128x64 | I2C `0x3C/0x3D` | [README](src/displays/ssd1306/README.md) |
| displays | LCD1602 + PCF8574 | I2C `0x27/0x3F` | [README](src/displays/lcd1602/README.md) |
| displays | 5641AS 4-digit 7-seg | 12x GPIO (multiplexed) | [README](src/displays/seg7_5641as/README.md) |
| sensors | HC-SR04 | 2x GPIO (TRIG/ECHO) | [README](src/sensors/hcsr04/README.md) |
| sensors | MQ-3 | ADC (+ optional DO) | [README](src/sensors/mq3/README.md) |
| sensors | BMP280 | I2C `0x76/0x77` | [README](src/sensors/bmp280/README.md) |
| actuators | SG90 servo | PWM 50 Hz | [README](src/actuators/sg90/README.md) |
| input | KY-040 rotary encoder | 3x GPIO | [README](src/input/rotary_encoder/README.md) |
| memory | AT24C02 | I2C `0x50..0x57` | [README](src/memory/at24c02/README.md) |
| memory | 24LC02B | I2C `0x50` | [README](src/memory/eeprom_24lc02/README.md) |
| rfid | MFRC522 (RC522) | SPI Mode 0 / I2C `0x28` | [README](src/rfid/mfrc522/README.md) |

## Quick start

### ESP32 + MicroPython
```powershell
python -m mpremote connect COMx cp src/displays/ssd1306/esp32-micropython/ssd1306.py :ssd1306.py
```
```python
from ssd1306 import SSD1306_I2C
```
Copy only the driver files you need to the board root (or to a `lib/` folder) and import them by file name.

### STM32 + pure C
1. Copy `src/common/stm32-pure-c/*` and the device's `*.h` / `*.c` into your CubeIDE project (`Core/Inc`, `Core/Src`).
2. Call `stm32_port_dwt_init()` once after `SystemClock_Config()`.
3. Wrap your HAL handles with `stm32_port_i2c(...)`, `stm32_port_gpio(...)`, `stm32_port_pwm(...)`, `stm32_port_adc(...)` and pass them to the driver `*_init()`.

The drivers only talk to hardware through the callbacks in [`hal_if.h`](src/common/stm32-pure-c/hal_if.h), so porting to another MCU means writing a new `*_port.c`.

## Verified

All C drivers compile cleanly with `arm-none-eabi-gcc -mcpu=cortex-m4 -mfpu=fpv4-sp-d16 -mfloat-abi=hard -Os -std=c99 -Wall -Wextra -Werror`.

## Contributing & license

See [CONTRIBUTING.md](CONTRIBUTING.md), [AGENTS.md](AGENTS.md) and [LICENSE](LICENSE) (MIT).
