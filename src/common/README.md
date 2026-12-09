# common / stm32-pure-c

Shared glue for all C drivers.

| File | Purpose |
| :--- | :--- |
| `hal_if.h` | Platform-agnostic callbacks: `hal_time_t`, `hal_i2c_t`, `hal_gpio_t`, `hal_pwm_t`, `hal_adc_t`, `hal_spi_t`. Drivers depend only on this. |
| `stm32_hal_port.h/.c` | STM32Cube HAL implementation of those callbacks (I2C write/mem-read/is-ready/recover, SPI transfer, GPIO, TIM PWM, ADC, DWT-based µs timing). |

## Usage
```c
#include "stm32_hal_port.h"

stm32_port_dwt_init();                              /* once, after SystemClock_Config() */
hal_time_t t   = stm32_port_time();
hal_i2c_t  i2c = stm32_port_i2c(&i2c_ctx, &hi2c2, 100);
hal_gpio_t g   = stm32_port_gpio(&gpio_ctx, GPIOA, GPIO_PIN_1);
hal_pwm_t  pwm = stm32_port_pwm(&pwm_ctx, &htim3, TIM_CHANNEL_1);   /* 1 MHz tick, ARR=19999 */
hal_adc_t  adc = stm32_port_adc(&adc_ctx, &hadc1, 3300);
hal_spi_t  spi = stm32_port_spi(&spi_ctx, &hspi1, 100);
```
`stm32_hal_port.h` includes `main.h` – change it to your family header (`stm32f4xx_hal.h`, …) if needed. Cortex-M0/M0+ have no DWT: replace the µs timer with a hardware timer counter.

## Instructions for agents
- This is the **only** place where HAL headers may be included.
- New hardware capability → extend `hal_if.h` with an *optional* callback (NULL-checked in drivers) and implement it in `stm32_hal_port.c`.
- Porting to another MCU = add a new `<mcu>_port.{h,c}` implementing the same callbacks; do not touch device drivers.
