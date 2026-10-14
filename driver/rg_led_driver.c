#include "rg_led_driver.h"

#define RG_LED_RED_PWM_TIMER_HZ 1000000U
#define RG_LED_RED_PWM_PERIOD_US 1000U
#define RG_LED_RED_PWM_MIN_INTERVAL_US 1U

static uint8_t current_led_mode = RG_LED_MODE_OFF;
static volatile uint8_t red_pwm_enabled = 0;
static volatile uint8_t red_pwm_output_high = 0;
static volatile uint16_t red_pwm_on_us = 0;
static volatile uint16_t red_pwm_off_us = RG_LED_RED_PWM_PERIOD_US;

static void rg_led_driver_red_pwm_timer_init(void);
static void rg_led_driver_red_pwm_timer_start(uint16_t first_interval_us);
static void rg_led_driver_red_pwm_timer_stop(void);
static void rg_led_driver_red_pwm_timer_schedule(uint16_t interval_us);
static void rg_led_driver_red_pwm_write(uint8_t enabled);

/**
 * 初始化红绿双色灯输出引脚
 * 红绿灯高电平点亮，上电默认先输出低电平熄灭
 */
void rg_led_driver_init(void)
{
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();

    GPIO_InitTypeDef GPIO_InitStruct;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;

    GPIO_InitStruct.Pin = GPIO_PIN_7;
    HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_7, GPIO_PIN_RESET);

    GPIO_InitStruct.Pin = GPIO_PIN_1;
    HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);
    HAL_GPIO_WritePin(GPIOC, GPIO_PIN_1, GPIO_PIN_RESET);

    rg_led_driver_red_pwm_timer_init();
    rg_led_driver_set(RG_LED_MODE_OFF);
}

void rg_led_driver_deinit(void)
{
    rg_led_driver_red_pwm_timer_stop();
    HAL_NVIC_DisableIRQ(TIM14_IRQn);
    __HAL_RCC_TIM14_CLK_DISABLE();
    rg_led_driver_red_pwm_write(0);
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_7, GPIO_PIN_RESET);
    current_led_mode = RG_LED_MODE_OFF;
}

/**
 * 设置红绿双色灯显示模式
 * @param led_mode 参考 RG_LED_MODE_* 定义
 */
void rg_led_driver_set(uint8_t led_mode)
{
    if ((led_mode == current_led_mode) && (!red_pwm_enabled)) {
        return;
    }

    rg_led_driver_red_pwm_timer_stop();
    current_led_mode = led_mode;

    HAL_GPIO_WritePin(GPIOC, GPIO_PIN_1, (led_mode == RG_LED_MODE_RED || led_mode == RG_LED_MODE_YELLOW) ? GPIO_PIN_SET : GPIO_PIN_RESET);
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_7, (led_mode == RG_LED_MODE_GREEN || led_mode == RG_LED_MODE_YELLOW) ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

void rg_led_driver_set_red_breath(uint16_t duty)
{
    uint16_t on_us;
    uint16_t off_us;
    uint32_t primask;

    if (duty > RG_LED_PWM_DUTY_MAX) {
        duty = RG_LED_PWM_DUTY_MAX;
    }

    current_led_mode = RG_LED_MODE_RED_BREATH;
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_7, GPIO_PIN_RESET);

    if (duty == 0U) {
        rg_led_driver_red_pwm_timer_stop();
        rg_led_driver_red_pwm_write(0);
        return;
    }

    if (duty >= RG_LED_PWM_DUTY_MAX) {
        rg_led_driver_red_pwm_timer_stop();
        rg_led_driver_red_pwm_write(1);
        return;
    }

    on_us = (uint16_t)(((uint32_t)duty * RG_LED_RED_PWM_PERIOD_US) / RG_LED_PWM_DUTY_MAX);
    if (on_us < RG_LED_RED_PWM_MIN_INTERVAL_US) {
        on_us = RG_LED_RED_PWM_MIN_INTERVAL_US;
    } else if (on_us >= RG_LED_RED_PWM_PERIOD_US) {
        on_us = RG_LED_RED_PWM_PERIOD_US - RG_LED_RED_PWM_MIN_INTERVAL_US;
    }
    off_us = RG_LED_RED_PWM_PERIOD_US - on_us;

    primask = __get_PRIMASK();
    __disable_irq();
    red_pwm_on_us = on_us;
    red_pwm_off_us = off_us;
    red_pwm_enabled = 1;
    if ((TIM14->CR1 & TIM_CR1_CEN) == 0U) {
        red_pwm_output_high = 1;
        rg_led_driver_red_pwm_write(1);
        rg_led_driver_red_pwm_timer_start(red_pwm_on_us);
    }
    if (primask == 0U) {
        __enable_irq();
    }
}

/**
 * 获取当前双色灯模式缓存值
 * @return 当前灯模式
 */
uint8_t rg_led_driver_get_mode(void)
{
    return current_led_mode;
}

static void rg_led_driver_red_pwm_timer_init(void)
{
    uint32_t prescaler = SystemCoreClock / RG_LED_RED_PWM_TIMER_HZ;

    if (prescaler == 0U) {
        prescaler = 1U;
    }

    __HAL_RCC_TIM14_CLK_ENABLE();
    __HAL_RCC_TIM14_FORCE_RESET();
    __HAL_RCC_TIM14_RELEASE_RESET();

    TIM14->CR1 = 0U;
    TIM14->PSC = prescaler - 1U;
    TIM14->ARR = RG_LED_RED_PWM_PERIOD_US - 1U;
    TIM14->CNT = 0U;
    TIM14->DIER = 0U;
    TIM14->SR = 0U;
    TIM14->EGR = TIM_EGR_UG;
    TIM14->SR = 0U;

    HAL_NVIC_SetPriority(TIM14_IRQn, 2, 0);
    HAL_NVIC_EnableIRQ(TIM14_IRQn);
}

static void rg_led_driver_red_pwm_timer_start(uint16_t first_interval_us)
{
    rg_led_driver_red_pwm_timer_schedule(first_interval_us);
    TIM14->SR = 0U;
    TIM14->DIER |= TIM_DIER_UIE;
    TIM14->CR1 |= TIM_CR1_CEN;
}

static void rg_led_driver_red_pwm_timer_stop(void)
{
    TIM14->CR1 &= ~TIM_CR1_CEN;
    TIM14->DIER &= ~TIM_DIER_UIE;
    TIM14->SR = 0U;
    red_pwm_enabled = 0;
    red_pwm_output_high = 0;
}

static void rg_led_driver_red_pwm_timer_schedule(uint16_t interval_us)
{
    if (interval_us < RG_LED_RED_PWM_MIN_INTERVAL_US) {
        interval_us = RG_LED_RED_PWM_MIN_INTERVAL_US;
    }

    TIM14->ARR = (uint32_t)interval_us - 1U;
    TIM14->CNT = 0U;
}

static void rg_led_driver_red_pwm_write(uint8_t enabled)
{
    GPIOC->BSRR = enabled ? GPIO_BSRR_BS1 : GPIO_BSRR_BR1;
}

void TIM14_IRQHandler(void)
{
    uint16_t next_interval_us;

    if ((TIM14->SR & TIM_SR_UIF) == 0U) {
        return;
    }

    TIM14->SR = 0U;

    if (!red_pwm_enabled) {
        rg_led_driver_red_pwm_write(0);
        return;
    }

    if (red_pwm_output_high) {
        red_pwm_output_high = 0;
        rg_led_driver_red_pwm_write(0);
        next_interval_us = red_pwm_off_us;
    } else {
        red_pwm_output_high = 1;
        rg_led_driver_red_pwm_write(1);
        next_interval_us = red_pwm_on_us;
    }

    rg_led_driver_red_pwm_timer_schedule(next_interval_us);
}
