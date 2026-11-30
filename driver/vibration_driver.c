#include "vibration_driver.h"

static uint8_t vibration_enabled = 0;

/**
 * 振动电机驱动初始化
 */
void vibration_driver_init(void)
{
    GPIO_InitTypeDef GPIO_InitStruct;

    __HAL_RCC_GPIOA_CLK_ENABLE();

    // 先输出低电平再初始化 GPIO，避免配置期间误触发振动。
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_1, GPIO_PIN_RESET);
    GPIO_InitStruct.Pin = GPIO_PIN_1;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_PULLDOWN;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    vibration_enabled = 0;
}

/**
 * 设置振动电机状态
 */
void vibration_driver_set(uint8_t enabled)
{
    vibration_enabled = enabled ? 1U : 0U;
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_1, vibration_enabled ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

/**
 * 获取当前振动电机输出状态
 */
uint8_t vibration_driver_get(void)
{
    return vibration_enabled;
}
