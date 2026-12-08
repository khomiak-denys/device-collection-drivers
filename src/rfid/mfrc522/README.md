# MFRC522 (RC522) – 13.56 MHz RFID/NFC Reader/Writer

NXP **MFRC522** contactless reader/writer IC (`datasheet/RC522.PDF`, Rev. 3.4) for ISO/IEC 14443-A / MIFARE cards (MIFARE Classic 1K/4K, Ultralight, NTAG, 4-/7-/10-byte UIDs).

- **Interfaces**:
  - **SPI Mode 0** (`CPOL=0, CPHA=0`), MSB first, up to `10 Mbit/s` (`RC522.PDF` Section 8.1.2, pp. 9–10).
  - **I2C** Fast mode up to `400 kHz` (also HS mode up to `3.4 Mbit/s`), 7-bit address **`0x28..0x2F`** when `EA=0` (default **`0x28`**) (`RC522.PDF` Section 8.1.4, pp. 15–22).
- **Supply & logic**: `2.5 .. 3.6 V` (typ `3.3 V`), peak `IDD(TVDD)` up to `100 mA` (`60 mA` typ) during RF carrier (`RC522.PDF` Tables 151 & 153, pp. 71, 74).

> [!WARNING]
> **MFRC522 and ESP32-C3 are strictly 3.3 V devices (NOT 5 V tolerant).** Power the RC522 module from `3V3` — never connect `VCC` to `5V`/`VBUS` (`VI max = VDD(PVDD) + 0.5 V`, Table 150, p. 71).

> [!NOTE]
> Standard blue `RFID-RC522` boards hardwire pin 1 (`I2C`) to `GND` (SPI mode only). To use I2C, use an I2C-configured RC522 module (e.g. M5Stack RFID / WS1850S / I2C RC522 breakout at `0x28`) or rewire MFRC522 pin 1 (`I2C` → `3.3 V`) and pin 32 (`EA` → `GND`).

## Wiring (ESP32-C3 Mini / SuperMini)

### Option A: Shared I2C Bus (RC522 + SSD1306 OLED)

Shares `SDA`/`SCL` at `400 kHz` with an SSD1306 OLED (`0x3C`), keeping `GPIO9` (BOOT) and `GPIO8` (onboard LED) free.

| Signal | RC522 (I2C mode) | SSD1306 OLED | ESP32-C3 Mini GPIO |
| :--- | :--- | :--- | :--- |
| Power (`3.3 V`) | `VCC` / `3.3V` | `VCC` | `3V3` |
| Ground | `GND` | `GND` | `GND` |
| I2C `SDA` | `SDA` (pin 24) | `SDA` | `GPIO6` |
| I2C `SCL` | `SCL` (D7, pin 31) | `SCL` | `GPIO7` |
| Hard Reset (optional) | `RST` (`NRSTPD`) | — | `GPIO10` (or tie to `3V3`, pass `rst=None`) |

### Option B: SPI Mode

Uses ESP32-C3's native FSPI (`SPI(1)`) pins (`GPIO4..GPIO7`) plus `GPIO10` for `RST`, keeping `GPIO9` (BOOT) and `GPIO8` (strapping / onboard LED) untouched.

| RC522 Module Pin | Function | ESP32-C3 Mini GPIO | Notes |
| :--- | :--- | :--- | :--- |
| `3.3V` | Power (`2.5..3.6 V`) | `3V3` | Up to ~100 mA peak RF current |
| `GND` | Ground | `GND` | Common ground |
| `SCK` | SPI Clock | `GPIO4` | Native FSPI `SCK` |
| `MOSI` | SPI Master Out | `GPIO6` | Native FSPI `MOSI` |
| `MISO` | SPI Master In | `GPIO5` | Native FSPI `MISO` |
| `SDA` (`NSS`) | SPI Chip Select (active LOW) | `GPIO7` | Native FSPI `CS` (controlled as GPIO) |
| `RST` (`NRSTPD`) | Hard Reset / Power-down (active LOW) | `GPIO10` | Optional (`None` uses `SoftReset`) |
| `IRQ` | Interrupt output | Not connected | Driver polls `ComIrqReg` |

> Note: On SPI RC522 breakout boards, the SPI chip-select pin is labeled **`SDA`** (which is `NSS` in SPI mode per `RC522.PDF` Table 5, p. 8).

## MicroPython – `esp32-micropython/mfrc522.py`

### I2C example
```python
from machine import I2C, Pin
from mfrc522 import MFRC522_I2C, DEFAULT_I2C_ADDR

i2c = I2C(0, sda=Pin(6), scl=Pin(7), freq=400_000)
rfid = MFRC522_I2C(i2c, addr=DEFAULT_I2C_ADDR, rst=10)  # addr=0x28

uid = rfid.read_uid()
if uid is not None:
    print("UID:", uid.hex())
    rfid.halt()
```

### SPI example
```python
import time
from machine import Pin, SPI
from mfrc522 import MFRC522, PICC_AUTH_KEY_A, DEFAULT_KEY

spi = SPI(1, baudrate=1_000_000, polarity=0, phase=0,
          sck=Pin(4), mosi=Pin(6), miso=Pin(5))
rfid = MFRC522(spi, cs=7, rst=10)

print("MFRC522 VersionReg:", hex(rfid.get_version()))  # e.g. 0x91 / 0x92

while True:
    uid = rfid.read_uid()
    if uid is not None:
        print("UID:", uid.hex(), "SAK:", hex(rfid.last_sak))
        if rfid.auth(PICC_AUTH_KEY_A, 4, DEFAULT_KEY, uid):
            block = rfid.read_block(4)
            print("Block 4:", block)
            rfid.stop_crypto1()
        rfid.halt()
    time.sleep_ms(200)
```

Other methods: `write_block(block_addr, data16)`, `request(PICC_WUPA)`, `set_antenna_gain(0..7)`, `antenna_on/off()`, `power_down(hard=False)`, `wake_up()`, `calc_crc(data)`.

## Pure C – `stm32-pure-c/mfrc522.{h,c}`

### I2C example
```c
#include "stm32_hal_port.h"
#include "mfrc522.h"

static stm32_i2c_ctx_t i2c_ctx;
static mfrc522_t rfid;

hal_i2c_t i2c = stm32_port_i2c(&i2c_ctx, &hi2c1, 100);
if (mfrc522_init_i2c(&rfid, i2c, MFRC522_DEFAULT_I2C_ADDR, NULL, stm32_port_time())) {
    mfrc522_uid_t uid;
    if (mfrc522_read_uid(&rfid, &uid) == MFRC522_OK) {
        mfrc522_halt(&rfid);
    }
}
```

### SPI example
Configure CubeMX `SPIx` as **Full-Duplex Master**, **8-bit**, **MSB First**, **CPOL = Low**, **CPHA = 1 Edge** (SPI Mode 0), `NSS = Software`, baud rate `<= 10 Mbit/s` (e.g. 1–4 MHz).

```c
#include "stm32_hal_port.h"
#include "mfrc522.h"

static stm32_spi_ctx_t spi_ctx;
static stm32_gpio_ctx_t cs_ctx, rst_ctx;
static mfrc522_t rfid;

hal_spi_t spi = stm32_port_spi(&spi_ctx, &hspi1, 100);
hal_gpio_t cs  = stm32_port_gpio(&cs_ctx, GPIOA, GPIO_PIN_4);
hal_gpio_t rst = stm32_port_gpio(&rst_ctx, GPIOB, GPIO_PIN_0);

if (mfrc522_init(&rfid, spi, cs, &rst, stm32_port_time())) {
    mfrc522_uid_t uid;
    if (mfrc522_read_uid(&rfid, &uid) == MFRC522_OK) {
        const uint8_t key[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
        uint8_t block[16];
        if (mfrc522_auth(&rfid, MFRC522_PICC_AUTH_KEY_A, 4, key, &uid) == MFRC522_OK) {
            mfrc522_read_block(&rfid, 4, block);
            mfrc522_stop_crypto1(&rfid);
        }
        mfrc522_halt(&rfid);
    }
}
```

## Instructions for agents
- **SPI address byte** (`RC522.PDF` Table 8, p. 10): write = `(reg << 1) & 0x7E`, read = `((reg << 1) & 0x7E) | 0x80`. For multi-byte SPI reads (Table 6, p. 9), repeat the read address byte on MOSI and terminate with `0x00`.
- **I2C register addressing** (`RC522.PDF` Section 8.1.4.6–8.1.4.7, Fig. 17, pp. 18–19): register byte is **`reg & 0x3F` (NOT shifted left)**; default 7-bit address is `0x28` (`0x28..0x2F` when `EA=0`).
- Keep hardware timer settings (`TModeReg=0x80`, `TPrescalerReg=0xA9` → 25 µs tick per Section 8.5 p. 30, `TReload=1000` → 25 ms) plus bounded software timeout loops so `transceive`/`calc_crc` never hang if the bus is disconnected.
- Always call `mfrc522_stop_crypto1()` / `stop_crypto1()` after an authenticated MIFARE session before selecting another card.
- Support 4-, 7-, and 10-byte UIDs via cascade tag `0x88` (`CL1=0x93, CL2=0x95, CL3=0x97`).
- Do not add vendor headers to `mfrc522.c`; use `hal_spi_t`, `hal_i2c_t`, `hal_gpio_t`, and `hal_time_t` from `hal_if.h` only.
- Datasheet PDF is stored at `datasheet/RC522.PDF`.
