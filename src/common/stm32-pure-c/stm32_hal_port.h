/*
 * stm32_hal_port.h - STM32Cube HAL adapter implementing hal_if.h callbacks
 * Drop drivers/ + port/stm32_hal_port.{h,c} into any STM32CubeIDE project
 * and include your MCU's main.h (which includes stm32xxxx_hal.h).
 */
#ifndef STM32_HAL_PORT_H
#define STM32_HAL_PORT_H

#include "hal_if.h"
#include "main.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    I2C_HandleTypeDef *hi2c;
    uint32_t timeout_ms;
} stm32_i2c_ctx_t;

typedef struct {
    GPIO_TypeDef *port;
    uint16_t pin;
} stm32_gpio_ctx_t;

typedef struct {
    TIM_HandleTypeDef *htim;
    uint32_t channel; /* Timer configured for 1 MHz tick, ARR=19999 (50 Hz) */
} stm32_pwm_ctx_t;

typedef struct {
    ADC_HandleTypeDef *hadc;
    uint32_t vref_mv;
} stm32_adc_ctx_t;

#ifdef HAL_SPI_MODULE_ENABLED
typedef struct {
    SPI_HandleTypeDef *hspi;
    uint32_t timeout_ms;
} stm32_spi_ctx_t;
#endif

void stm32_port_dwt_init(void);
hal_time_t stm32_port_time(void);

hal_i2c_t stm32_port_i2c(stm32_i2c_ctx_t *ctx, I2C_HandleTypeDef *hi2c, uint32_t timeout_ms);
hal_gpio_t stm32_port_gpio(stm32_gpio_ctx_t *ctx, GPIO_TypeDef *port, uint16_t pin);
hal_pwm_t stm32_port_pwm(stm32_pwm_ctx_t *ctx, TIM_HandleTypeDef *htim, uint32_t channel);
hal_adc_t stm32_port_adc(stm32_adc_ctx_t *ctx, ADC_HandleTypeDef *hadc, uint32_t vref_mv);
#ifdef HAL_SPI_MODULE_ENABLED
hal_spi_t stm32_port_spi(stm32_spi_ctx_t *ctx, SPI_HandleTypeDef *hspi, uint32_t timeout_ms);
#endif

#ifdef __cplusplus
}
#endif

#endif /* STM32_HAL_PORT_H */
