#include "vibration_driver.h"
#include "Constant.h"
#include "swd_recovery_driver.h"

static uint8_t vibration_enabled = 0;

/**
 * 振动电机驱动初始化
 */
void vibration_driver_init(void)
{
#if EXTERN_MCU_SWD_PIN_REUSE_ENABLED
    GPIO_InitTypeDef GPIO_InitStruct;

    if (swd_recovery_driver_is_active()) {
        vibration_enabled = 0;
        return;
    }

    __HAL_RCC_GPIOA_CLK_ENABLE();

    // PA2 与 SWCLK 共用，只有显式开启业务复用时才切换为马达输出。
    // 先输出低电平再初始化 GPIO，避免配置期间误触发振动。
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_2, GPIO_PIN_RESET);
    GPIO_InitStruct.Pin = GPIO_PIN_2;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_PULLDOWN;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);
#endif

    vibration_enabled = 0;
}

/**
 * 设置振动电机状态
 */
void vibration_driver_set(uint8_t enabled)
{
#if EXTERN_MCU_SWD_PIN_REUSE_ENABLED
    if (swd_recovery_driver_is_active()) {
        vibration_enabled = 0;
        return;
    }
    vibration_enabled = enabled ? 1U : 0U;
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_2, vibration_enabled ? GPIO_PIN_SET : GPIO_PIN_RESET);
#else
    // 保留 SWCLK 时不访问 PA2，状态接口始终返回软件禁用。
    (void)enabled;
    vibration_enabled = 0;
#endif
}

/**
 * 获取当前振动电机输出状态
 */
uint8_t vibration_driver_get(void)
{
    return swd_recovery_driver_is_active() ? 0U : vibration_enabled;
}
