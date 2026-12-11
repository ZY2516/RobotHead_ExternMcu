#include "swd_recovery_driver.h"
#include "Constant.h"
#include "key_driver.h"

// 上电判定期间默认保护下载引脚，确认恢复后锁存到下一次启动。
static volatile uint8_t swd_recovery_active = 1;
#if EXTERN_MCU_SWD_PIN_REUSE_ENABLED
static uint8_t swd_recovery_startup_pending = 0;
static uint32_t swd_recovery_startup_tick = 0;
static uint8_t swd_recovery_a_held = 0;
static uint32_t swd_recovery_press_tick = 0;

/**
 * 将 PB6/PA2 恢复为 AF0 SWD，整个切换过程禁止事件中断插入
 * 不修改 PC0 和芯片选项字节，不停止任务调度和看门狗喂狗
 */
static void swd_recovery_driver_restore_pins(void)
{
    GPIO_InitTypeDef GPIO_InitStruct;
    uint32_t primask = __get_PRIMASK();

    __disable_irq();
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();

    if (!swd_recovery_active) {
        // 切换前先停止业务输出；锁存后所有业务写引脚操作都必须跳过。
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_2, GPIO_PIN_RESET);
        HAL_GPIO_WritePin(GPIOB, GPIO_PIN_6, GPIO_PIN_RESET);
    }
    swd_recovery_active = 1;

    // 仅在调试器暂停内核时冻结看门狗，避免下载/调试期间超时复位后再次占用 SWD。
    __HAL_RCC_DBGMCU_CLK_ENABLE();
    __HAL_DBGMCU_FREEZE_IWDG();

    GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
    GPIO_InitStruct.Alternate = GPIO_AF0_SWJ;
    GPIO_InitStruct.Pin = GPIO_PIN_6;
    GPIO_InitStruct.Pull = GPIO_PULLUP;
    HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);
    GPIO_InitStruct.Pin = GPIO_PIN_2;
    GPIO_InitStruct.Pull = GPIO_PULLDOWN;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    if (primask == 0U) {
        __enable_irq();
    }
}
#endif

/**
 * 功能按键已初始化后，优先检查上电 A 键恢复入口
 */
void swd_recovery_driver_init(void)
{
#if EXTERN_MCU_SWD_PIN_REUSE_ENABLED
    swd_recovery_active = 1;
    swd_recovery_startup_pending = 1;
    swd_recovery_startup_tick = HAL_GetTick();
    swd_recovery_a_held = 0;
    swd_recovery_press_tick = 0;
#else
    swd_recovery_active = 1;
#endif
}

/**
 * 上电时确认 A 连续按下 1 秒，运行中按消抖后的状态独立计时恢复
 * 不依赖事件槽位和主控读取，上电判定不阻塞电源按键和其他任务
 */
void swd_recovery_driver_task(void)
{
#if EXTERN_MCU_SWD_PIN_REUSE_ENABLED
    uint32_t now = HAL_GetTick();

    if (swd_recovery_startup_pending) {
        // 原始电平一旦松开就取消上电恢复，避免上拉充电或松手消抖延迟造成误判。
        if ((!key_driver_get_raw_pressed_state(KEY_EVENT_INDEX_A)) || (!key_driver_get_pressed_state(KEY_EVENT_INDEX_A))) {
            swd_recovery_startup_pending = 0;
            swd_recovery_active = 0;
        } else if ((uint32_t)(now - swd_recovery_startup_tick) >= EXTERN_MCU_SWD_STARTUP_HOLD_MS) {
            swd_recovery_startup_pending = 0;
            swd_recovery_driver_restore_pins();
        }
        return;
    }

    if (swd_recovery_active) {
        return;
    }

    if (!key_driver_get_pressed_state(KEY_EVENT_INDEX_A)) {
        swd_recovery_a_held = 0;
        return;
    }

    if (!swd_recovery_a_held) {
        swd_recovery_a_held = 1;
        swd_recovery_press_tick = now;
    }
    if ((uint32_t)(now - swd_recovery_press_tick) >= EXTERN_MCU_SWD_RECOVERY_HOLD_MS) {
        swd_recovery_driver_restore_pins();
    }
#endif
}

/**
 * 获取当前 SWD 保留状态，供业务驱动统一避让下载引脚
 */
uint8_t swd_recovery_driver_is_active(void)
{
    return swd_recovery_active;
}
