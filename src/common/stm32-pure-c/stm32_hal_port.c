/*
 * stm32_hal_port.c - STM32Cube HAL adapter for portable C99 drivers
 */
#include "stm32_hal_port.h"

static uint32_t s_last_cyccnt = 0;
static uint64_t s_total_cycles = 0;

void stm32_port_dwt_init(void) {
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    s_last_cyccnt = 0;
    s_total_cycles = 0;
}

static void port_delay_ms(uint32_t ms) {
    HAL_Delay(ms);
}

static void port_delay_us(uint32_t us) {
    uint32_t cycles = (SystemCoreClock / 1000000u) * us;
    uint32_t start = DWT->CYCCNT;
    while ((DWT->CYCCNT - start) < cycles) {
        /* busy wait */
    }
}

static uint32_t port_ticks_ms(void) {
    return HAL_GetTick();
}

static uint64_t port_ticks_us(void) {
    uint32_t now = DWT->CYCCNT;
    s_total_cycles += (uint32_t)(now - s_last_cyccnt);
    s_last_cyccnt = now;
    return s_total_cycles / (SystemCoreClock / 1000000u);
}

hal_time_t stm32_port_time(void) {
    hal_time_t t = {
        .delay_ms = port_delay_ms,
        .delay_us = port_delay_us,
        .ticks_ms = port_ticks_ms,
        .ticks_us = port_ticks_us,
    };
    return t;
}

static void port_i2c_recover(void *vctx) {
    stm32_i2c_ctx_t *ctx = (stm32_i2c_ctx_t *)vctx;
    I2C_HandleTypeDef *hi2c = ctx->hi2c;

#ifdef I2C1
    if (hi2c->Instance == I2C1) {
        __HAL_RCC_I2C1_FORCE_RESET();
        __HAL_RCC_I2C1_RELEASE_RESET();
    }
#endif
#ifdef I2C2
    if (hi2c->Instance == I2C2) {
        __HAL_RCC_I2C2_FORCE_RESET();
        __HAL_RCC_I2C2_RELEASE_RESET();
    }
#endif
#ifdef I2C3
    if (hi2c->Instance == I2C3) {
        __HAL_RCC_I2C3_FORCE_RESET();
        __HAL_RCC_I2C3_RELEASE_RESET();
    }
#endif
    (void)HAL_I2C_Init(hi2c);
}

static bool port_i2c_write(void *vctx, uint8_t addr7, const uint8_t *data, size_t len) {
    stm32_i2c_ctx_t *ctx = (stm32_i2c_ctx_t *)vctx;
    HAL_StatusTypeDef st = HAL_I2C_Master_Transmit(
        ctx->hi2c, (uint16_t)(addr7 << 1), (uint8_t *)data, (uint16_t)len, ctx->timeout_ms
    );
    if (st != HAL_OK) {
        uint32_t err = HAL_I2C_GetError(ctx->hi2c);
        if (st == HAL_BUSY || (err & HAL_I2C_ERROR_TIMEOUT) != 0u) {
            port_i2c_recover(ctx);
        }
        return false;
    }
    return true;
}

static bool port_i2c_mem_read(void *vctx, uint8_t addr7, uint8_t mem_addr, uint8_t *data, size_t len) {
    stm32_i2c_ctx_t *ctx = (stm32_i2c_ctx_t *)vctx;
    HAL_StatusTypeDef st = HAL_I2C_Mem_Read(
        ctx->hi2c, (uint16_t)(addr7 << 1), mem_addr, I2C_MEMADD_SIZE_8BIT,
        data, (uint16_t)len, ctx->timeout_ms
    );
    if (st != HAL_OK) {
        uint32_t err = HAL_I2C_GetError(ctx->hi2c);
        if (st == HAL_BUSY || (err & HAL_I2C_ERROR_TIMEOUT) != 0u) {
            port_i2c_recover(ctx);
        }
        return false;
    }
    return true;
}

static bool port_i2c_is_ready(void *vctx, uint8_t addr7) {
    stm32_i2c_ctx_t *ctx = (stm32_i2c_ctx_t *)vctx;
    return HAL_I2C_IsDeviceReady(ctx->hi2c, (uint16_t)(addr7 << 1), 1u, ctx->timeout_ms) == HAL_OK;
}

hal_i2c_t stm32_port_i2c(stm32_i2c_ctx_t *ctx, I2C_HandleTypeDef *hi2c, uint32_t timeout_ms) {
    ctx->hi2c = hi2c;
    ctx->timeout_ms = timeout_ms ? timeout_ms : 100u;
    hal_i2c_t i2c = {
        .ctx = ctx,
        .write = port_i2c_write,
        .mem_read = port_i2c_mem_read,
        .is_ready = port_i2c_is_ready,
        .recover = port_i2c_recover,
    };
    return i2c;
}

static void port_gpio_write(void *vctx, bool level) {
    stm32_gpio_ctx_t *ctx = (stm32_gpio_ctx_t *)vctx;
    HAL_GPIO_WritePin(ctx->port, ctx->pin, level ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

static bool port_gpio_read(void *vctx) {
    stm32_gpio_ctx_t *ctx = (stm32_gpio_ctx_t *)vctx;
    return HAL_GPIO_ReadPin(ctx->port, ctx->pin) == GPIO_PIN_SET;
}

hal_gpio_t stm32_port_gpio(stm32_gpio_ctx_t *ctx, GPIO_TypeDef *port, uint16_t pin) {
    ctx->port = port;
    ctx->pin = pin;
    hal_gpio_t g = {.ctx = ctx, .write = port_gpio_write, .read = port_gpio_read};
    return g;
}

static void port_pwm_set_us(void *vctx, uint32_t pulse_us) {
    stm32_pwm_ctx_t *ctx = (stm32_pwm_ctx_t *)vctx;
    __HAL_TIM_SET_COMPARE(ctx->htim, ctx->channel, pulse_us);
}

hal_pwm_t stm32_port_pwm(stm32_pwm_ctx_t *ctx, TIM_HandleTypeDef *htim, uint32_t channel) {
    ctx->htim = htim;
    ctx->channel = channel;
    HAL_TIM_PWM_Start(htim, channel);
    hal_pwm_t p = {.ctx = ctx, .set_pulse_us = port_pwm_set_us};
    return p;
}

static uint32_t port_adc_read_mv(void *vctx) {
    stm32_adc_ctx_t *ctx = (stm32_adc_ctx_t *)vctx;
    HAL_ADC_Start(ctx->hadc);
    if (HAL_ADC_PollForConversion(ctx->hadc, 10) != HAL_OK) {
        return 0;
    }
    uint32_t raw = HAL_ADC_GetValue(ctx->hadc);
    return (raw * ctx->vref_mv) / 4095u;
}

hal_adc_t stm32_port_adc(stm32_adc_ctx_t *ctx, ADC_HandleTypeDef *hadc, uint32_t vref_mv) {
    ctx->hadc = hadc;
    ctx->vref_mv = vref_mv ? vref_mv : 3300u;
    hal_adc_t a = {.ctx = ctx, .read_mv = port_adc_read_mv};
    return a;
}

#ifdef HAL_SPI_MODULE_ENABLED
static bool port_spi_transfer(void *vctx, const uint8_t *tx, uint8_t *rx, size_t len) {
    stm32_spi_ctx_t *ctx = (stm32_spi_ctx_t *)vctx;
    HAL_StatusTypeDef st;
    if (len == 0u) {
        return true;
    }
    if (tx != NULL && rx != NULL) {
        st = HAL_SPI_TransmitReceive(ctx->hspi, (uint8_t *)tx, rx, (uint16_t)len, ctx->timeout_ms);
    } else if (tx != NULL) {
        st = HAL_SPI_Transmit(ctx->hspi, (uint8_t *)tx, (uint16_t)len, ctx->timeout_ms);
    } else if (rx != NULL) {
        st = HAL_SPI_Receive(ctx->hspi, rx, (uint16_t)len, ctx->timeout_ms);
    } else {
        return false;
    }
    return st == HAL_OK;
}

hal_spi_t stm32_port_spi(stm32_spi_ctx_t *ctx, SPI_HandleTypeDef *hspi, uint32_t timeout_ms) {
    ctx->hspi = hspi;
    ctx->timeout_ms = timeout_ms ? timeout_ms : 100u;
    hal_spi_t s = {.ctx = ctx, .transfer = port_spi_transfer};
    return s;
}
#endif
