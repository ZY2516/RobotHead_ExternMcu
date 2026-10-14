#include "power_driver.h"

#define POWER_CHANNEL_COUNT 4
#define POWER_DEFAULT_DISABLE_MASK 0

typedef struct
{
    GPIO_TypeDef *gpio_group;
    uint16_t gpio_pin;
} Power_GPIO_Info;

static const Power_GPIO_Info power_gpio_list[POWER_CHANNEL_COUNT] = {
    {GPIOB, GPIO_PIN_5}, // MOTOR_POWER_M1
    {GPIOA, GPIO_PIN_0}, // MOTOR_POWER_M2
    {GPIOA, GPIO_PIN_1}, // MOTOR_POWER_M3
    {GPIOA, GPIO_PIN_3}, // MOTOR_POWER_M4
};

static uint8_t power_output_mask = 0;

/**
 * 写入单路电源控制引脚电平
 * @param channel 通道号 0~3
 * @param state 输出状态 0 关闭 1 打开
 */
static void power_driver_write_channel(uint8_t channel, uint8_t state)
{
    if (channel >= POWER_CHANNEL_COUNT) {
        return;
    }

    HAL_GPIO_WritePin(power_gpio_list[channel].gpio_group, power_gpio_list[channel].gpio_pin, state ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

/**
 * 初始化四路电源控制引脚
 * 上电默认输出低电平，不使能任何一路
 */
void power_driver_init(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();

    GPIO_InitTypeDef GPIO_InitStruct;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_PULLDOWN;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;

    for (uint8_t i = 0; i < POWER_CHANNEL_COUNT; i++) {
        GPIO_InitStruct.Pin = power_gpio_list[i].gpio_pin;
        HAL_GPIO_Init(power_gpio_list[i].gpio_group, &GPIO_InitStruct);
        HAL_GPIO_WritePin(power_gpio_list[i].gpio_group, power_gpio_list[i].gpio_pin, GPIO_PIN_RESET);
    }

    power_driver_write_mask(POWER_DEFAULT_DISABLE_MASK);
}

/**
 * 设置单路电源输出状态
 * @param channel 通道号 0~3
 * @param state 输出状态 0 关闭 1 打开
 */
void power_driver_set(uint8_t channel, uint8_t state)
{
    uint8_t target_state;

    if (channel >= POWER_CHANNEL_COUNT) {
        return;
    }

    target_state = state ? 1 : 0;

    if (((power_output_mask >> channel) & 0x01) == target_state) {
        return;
    }

    if (target_state) {
        power_output_mask |= (1 << channel);
    } else {
        power_output_mask &= ~(1 << channel);
    }

    power_driver_write_channel(channel, target_state);
}

/**
 * 批量写入四路电源状态位图
 * @param power_mask bit0~bit3 对应 M1~M4
 */
void power_driver_write_mask(uint8_t power_mask)
{
    uint8_t target_mask = power_mask & ((1 << POWER_CHANNEL_COUNT) - 1);

    for (uint8_t i = 0; i < POWER_CHANNEL_COUNT; i++) {
        uint8_t current_state = (power_output_mask >> i) & 0x01;
        uint8_t target_state = (target_mask >> i) & 0x01;

        if (current_state != target_state) {
            power_driver_write_channel(i, target_state);
        }
    }

    power_output_mask = target_mask;
}

/**
 * 获取当前缓存的四路电源位图
 * @return 电源状态位图
 */
uint8_t power_driver_get_mask(void)
{
    return power_output_mask;
}
