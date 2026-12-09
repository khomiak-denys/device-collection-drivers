# 5641AS – 4-Digit 7-Segment LED Display (Common-Cathode)

XLITX **5641AS** 0.56-inch (14.2 mm digit height), 4-digit, Ultra-Bright Red, **Common-Cathode (CC)** 7-segment display (`datasheet/5641AS.pdf`).

- **Electrical specs** (`5641AS.pdf`, p. 3, `Ta = 25 °C`):
  - Peak wavelength `λp = 640 nm` (typ, `IF = 10 mA`)
  - Forward voltage `VF = 1.8 V` (typ, `IF = 10 mA`)
  - Max continuous forward current per dice `Iaf = 30 mA`; peak `Ipf = 200 mA` (1/10 duty, 10 kHz)
  - Reverse voltage `Vr = 5 V`; operating temperature `-20 °C .. +75 °C`

## Physical Pinout (`5641AS.pdf`, p. 2)

Looking at the front with decimal points at the bottom: pins `1..6` run left-to-right along the bottom edge, and `7..12` run right-to-left along the top edge.

| 5641AS Pin | Function | Type |
| :--- | :--- | :--- |
| 1 | Segment **E** | Anode (shared) |
| 2 | Segment **D** | Anode (shared) |
| 3 | Segment **DP** | Anode (shared) |
| 4 | Segment **C** | Anode (shared) |
| 5 | Segment **G** | Anode (shared) |
| 6 | **DIG4** (rightmost) | Common Cathode |
| 7 | Segment **B** | Anode (shared) |
| 8 | **DIG3** | Common Cathode |
| 9 | **DIG2** | Common Cathode |
| 10 | Segment **F** | Anode (shared) |
| 11 | Segment **A** | Anode (shared) |
| 12 | **DIG1** (leftmost) | Common Cathode |

## Wiring (ESP32-C3 Mini / SuperMini)

> [!WARNING]
> **ESP32-C3 GPIOs are 3.3 V only (not 5 V tolerant).** Never power or drive any display pin from 5 V directly without external level-shifting/transistor drivers.
> **Always place series resistors on the 8 segment lines (`A..G, DP`) — never a single shared resistor on a `DIG` pin** (a shared digit resistor makes brightness vary with the number of lit segments, e.g. `1` vs `8`).

### Current & resistor selection
- **Direct GPIO drive (simplest, no transistors)**: use **470 Ω** resistors on each segment (`A..G, DP`). At `VDD = 3.3 V` and `VF ≈ 1.8 V`:
  - `Iseg ≈ (3.3 - 1.8) / 470 ≈ 3.2 mA` per segment.
  - Worst-case all 8 segments ON (`8.`): `8 × 3.2 mA ≈ 25.5 mA` sunk by one `DIG` pin (safe for ESP32-C3's 28 mA GPIO sink rating).
- **Higher brightness / STM32-safe drive (recommended for sustained high current)**: use **220 Ω** segment resistors (`~6.8 mA/seg`, up to `~54 mA/digit`) and drive `DIG1..DIG4` through **4× NPN low-side transistors** (`2N2222` / `BC547` / `S8050`, emitter to `GND`, collector to `DIGx`, `1 kΩ` base resistor to GPIO), passing `digit_active_high=True` (Python) / `true` (C).

### Pin mapping (ESP32-C3 Mini / SuperMini)

Avoid `GPIO9` (BOOT button). Keep strapping pins `GPIO2` and `GPIO8` only on segment anodes (never pulled low externally during boot), and use `GPIO20`/`GPIO21` only when the REPL/console runs over USB-Serial/JTAG (not UART0). Omit `DP` (`GPIO8`) and pass `None` as the 8th `seg_pins` entry if you want to keep the SuperMini onboard LED (`GPIO8`) free.

| 5641AS Pin | Signal | Series Resistor | ESP32-C3 GPIO | Notes |
| :--- | :--- | :--- | :--- | :--- |
| 12 | DIG1 | — (or NPN + 1 kΩ) | `GPIO0` | Safe non-strapping |
| 9 | DIG2 | — (or NPN + 1 kΩ) | `GPIO1` | Safe non-strapping |
| 8 | DIG3 | — (or NPN + 1 kΩ) | `GPIO3` | Safe non-strapping |
| 6 | DIG4 | — (or NPN + 1 kΩ) | `GPIO4` | Safe non-strapping |
| 11 | A | 470 Ω (220 Ω w/ NPN) | `GPIO5` | |
| 7 | B | 470 Ω (220 Ω w/ NPN) | `GPIO6` | |
| 4 | C | 470 Ω (220 Ω w/ NPN) | `GPIO7` | |
| 2 | D | 470 Ω (220 Ω w/ NPN) | `GPIO10` | |
| 1 | E | 470 Ω (220 Ω w/ NPN) | `GPIO20` | Free if USB-JTAG REPL |
| 10 | F | 470 Ω (220 Ω w/ NPN) | `GPIO21` | Free if USB-JTAG REPL |
| 5 | G | 470 Ω (220 Ω w/ NPN) | `GPIO2` | Strapping pin (anode output only) |
| 3 | DP | 470 Ω (220 Ω w/ NPN) | `GPIO8` | Optional; shares SuperMini LED |

## MicroPython – `esp32-micropython/seg7_5641as.py`

```python
import time
from seg7_5641as import Seg7_5641AS

# Segment order: (A, B, C, D, E, F, G, DP)
# Digit order:   (DIG1, DIG2, DIG3, DIG4)
disp = Seg7_5641AS(
    seg_pins=(5, 6, 7, 10, 20, 21, 2, 8),
    digit_pins=(0, 1, 3, 4),
    seg_active_high=True,
    digit_active_high=False,  # set True if using NPN low-side drivers on DIG1..DIG4
)

# Option 1: background hardware timer multiplexing (2 ms/digit -> 125 Hz)
disp.start_timer(timer_id=0, period_ms=2)
disp.show_float(23.5, decimals=1)
time.sleep(2)
disp.show_clock(12, 34, dot=True)
time.sleep(2)
disp.show_text("HELO")
time.sleep(2)
disp.deinit()

# Option 2: non-blocking main-loop polling (no hardware timer used)
# while True:
#     disp.poll(digit_us=2500)
```

Other methods: `show_int(value, leading_zeros=False)`, `show_hex(value, leading_zeros=True)`, `set_raw(pos, mask)`, `set_dp(pos, on)`, `clear()`, `off()`, `set_enabled(on)`, `step()`.

## Pure C – `stm32-pure-c/seg7_5641as.{h,c}`

```c
#include "stm32_hal_port.h"
#include "seg7_5641as.h"

static stm32_gpio_ctx_t seg_ctx[8], dig_ctx[4];
static seg7_5641as_t disp;

/* Example pin mapping (adjust ports/pins to your STM32 board) */
hal_gpio_t seg_pins[8] = {
    stm32_port_gpio(&seg_ctx[0], GPIOA, GPIO_PIN_0), /* A  */
    stm32_port_gpio(&seg_ctx[1], GPIOA, GPIO_PIN_1), /* B  */
    stm32_port_gpio(&seg_ctx[2], GPIOA, GPIO_PIN_2), /* C  */
    stm32_port_gpio(&seg_ctx[3], GPIOA, GPIO_PIN_3), /* D  */
    stm32_port_gpio(&seg_ctx[4], GPIOA, GPIO_PIN_4), /* E  */
    stm32_port_gpio(&seg_ctx[5], GPIOA, GPIO_PIN_5), /* F  */
    stm32_port_gpio(&seg_ctx[6], GPIOA, GPIO_PIN_6), /* G  */
    stm32_port_gpio(&seg_ctx[7], GPIOA, GPIO_PIN_7), /* DP (set {0} if unused) */
};
hal_gpio_t dig_pins[4] = {
    stm32_port_gpio(&dig_ctx[0], GPIOB, GPIO_PIN_0), /* DIG1 */
    stm32_port_gpio(&dig_ctx[1], GPIOB, GPIO_PIN_1), /* DIG2 */
    stm32_port_gpio(&dig_ctx[2], GPIOB, GPIO_PIN_2), /* DIG3 */
    stm32_port_gpio(&dig_ctx[3], GPIOB, GPIO_PIN_3), /* DIG4 */
};

seg7_5641as_init(&disp, seg_pins, dig_pins, stm32_port_time(),
                 SEG7_5641AS_SEG_ACTIVE_HIGH, SEG7_5641AS_DIG_ACTIVE_HIGH);
seg7_5641as_show_float(&disp, 23.5f, 1);

/* Option 1: call from a 2-2.5 ms timer ISR */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim) {
    if (htim->Instance == TIM2) {
        seg7_5641as_step(&disp);
    }
}

/* Option 2: call continuously in main loop (requires stm32_port_dwt_init() for ticks_us) */
/* seg7_5641as_poll(&disp, SEG7_5641AS_DEFAULT_DIGIT_US); */
```

## Instructions for agents
- Keep the anti-ghosting sequence in `step()` / `seg7_5641as_step()`: turn **all 4 digits OFF** → write segment pins `A..G[, DP]` → turn the target digit ON only when `enabled` and `buf[d] != 0` → advance `active_digit`.
- `step()` / `seg7_5641as_step()` must remain ISR-safe (no delays, no heap allocations, no logging).
- Keep identical segment bitmasks (`A=0x01, B=0x02, C=0x04, D=0x08, E=0x10, F=0x20, G=0x40, DP=0x80`) and identical font/formatting rules across `seg7_5641as.py` and `seg7_5641as.{h,c}`.
- Polarity defaults are `seg_active_high = true`, `digit_active_high = false` (direct common-cathode drive for `5641AS`); support `digit_active_high = true` for NPN low-side drivers and `seg_active_high = false, digit_active_high = true` for common-anode variants.
- Do not add vendor headers or `<math.h>`/`<stdio.h>` to `seg7_5641as.c`; use `hal_if.h` callbacks only.
- Datasheet PDF is stored at `datasheet/5641AS.pdf`.
