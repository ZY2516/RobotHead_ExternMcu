#include "led_driver.h"
#include "py32_driver.h"

/**
 * 初始化旧版单色 LED 引脚
 */
void led_driver_init()
{
    // 状态指示灯初始化
    GPIO_InitTypeDef GPIO_InitStruct;
    GPIO_InitStruct.Pin = GPIO_PIN_0;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

    led_driver_control(0); // 默认关闭状态指示灯
}

/**
 * 控制旧版单色 LED 开关
 * @param state 0 关闭 1 打开
 */
void led_driver_control(uint8_t state)
{
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_0, state ? GPIO_PIN_SET : GPIO_PIN_RESET);
}
