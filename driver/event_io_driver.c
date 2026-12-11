#include "event_io_driver.h"
#include "Constant.h"
#include "swd_recovery_driver.h"

static volatile uint8_t event_io_pending_flags = 0;

static void event_io_driver_update_notify_output(void);

/**
 * 根据待处理事件更新 EXT_I2C_INT 输出
 * 有任意事件时输出高电平，无事件时输出低电平。
 */
static void event_io_driver_update_notify_output(void)
{
#if EXTERN_MCU_SWD_PIN_REUSE_ENABLED
    if (!swd_recovery_driver_is_active()) {
        HAL_GPIO_WritePin(GPIOB, GPIO_PIN_6, event_io_pending_flags ? EVENT_IO_NOTIFY_ACTIVE_LEVEL : EVENT_IO_NOTIFY_IDLE_LEVEL);
    }
#endif
}

/**
 * 事件输入和主控通知引脚初始化
 */
void event_io_driver_init(void)
{
    GPIO_InitTypeDef GPIO_InitStruct;

    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();

    event_io_pending_flags = 0;
    event_io_driver_notify_init();

    // 三路事件信号都需要监测电平变化，因此统一使用双边沿 EXTI。
    GPIO_InitStruct.Mode = GPIO_MODE_IT_RISING_FALLING;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;

    GPIO_InitStruct.Pin = GPIO_PIN_2;
    HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

    GPIO_InitStruct.Pin = GPIO_PIN_5;
    HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

    GPIO_InitStruct.Pin = GPIO_PIN_7;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    // 清除初始化 GPIO 时可能产生的挂起标志，再开启对应中断。
    __HAL_GPIO_EXTI_CLEAR_IT(GPIO_PIN_2 | GPIO_PIN_5 | GPIO_PIN_7);
    HAL_NVIC_SetPriority(EXTI2_3_IRQn, 2, 0);
    HAL_NVIC_EnableIRQ(EXTI2_3_IRQn);
    HAL_NVIC_SetPriority(EXTI4_15_IRQn, 2, 0);
    HAL_NVIC_EnableIRQ(EXTI4_15_IRQn);
}

/**
 * 单独初始化主控通知输出，不清除已锁存事件，也不重新配置事件输入
 */
void event_io_driver_notify_init(void)
{
#if EXTERN_MCU_SWD_PIN_REUSE_ENABLED
    GPIO_InitTypeDef GPIO_InitStruct;
    uint32_t primask = __get_PRIMASK();

    __disable_irq();
    // PB6 与 SWDIO 共用，只有显式开启业务复用时才切换为通知输出。
    if (!swd_recovery_driver_is_active()) {
        __HAL_RCC_GPIOB_CLK_ENABLE();
        // 先写待处理事件对应电平再切换为输出，保留上电判定期间锁存的通知。
        event_io_driver_update_notify_output();
        GPIO_InitStruct.Pin = GPIO_PIN_6;
        GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
        GPIO_InitStruct.Pull = GPIO_NOPULL;
        GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
        HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);
    }
    if (primask == 0U) {
        __enable_irq();
    }
#endif
}

/**
 * 获取 RFID_INT 当前电平
 */
uint8_t event_io_driver_get_rfid_level(void)
{
    return HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_5) == GPIO_PIN_SET;
}

/**
 * 获取 TOUCH_INT 当前电平
 */
uint8_t event_io_driver_get_touch_level(void)
{
    return HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_2) == GPIO_PIN_SET;
}

/**
 * 获取 SD_CD 当前电平
 */
uint8_t event_io_driver_get_sd_cd_level(void)
{
    return HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_7) == GPIO_PIN_SET;
}

/**
 * 锁存待处理事件并拉高 EXT_I2C_INT
 */
void event_io_driver_latch(uint8_t event_flags)
{
    uint32_t primask;

    if (event_flags == 0U) {
        return;
    }

    primask = __get_PRIMASK();
    __disable_irq();
    event_io_pending_flags |= event_flags;
    event_io_driver_update_notify_output();
    if (primask == 0U) {
        __enable_irq();
    }
}

/**
 * 获取当前待处理事件
 */
uint8_t event_io_driver_get_flags(void)
{
    return event_io_pending_flags;
}

/**
 * 取出并清除全部待处理事件
 */
uint8_t event_io_driver_take_flags(void)
{
    uint32_t primask = __get_PRIMASK();
    uint8_t flags;

    __disable_irq();
    flags = event_io_pending_flags;
    event_io_pending_flags = 0;
    event_io_driver_update_notify_output();
    if (primask == 0U) {
        __enable_irq();
    }

    return flags;
}

/**
 * EXTI2_3 中断入口
 * PB2 对应 TOUCH_INT，任一边沿都锁存触摸事件。
 */
void EXTI2_3_IRQHandler(void)
{
    if (__HAL_GPIO_EXTI_GET_IT(GPIO_PIN_2) != RESET) {
        __HAL_GPIO_EXTI_CLEAR_IT(GPIO_PIN_2);
        event_io_driver_latch(EVENT_IO_TOUCH_FLAG);
    }
}

/**
 * EXTI4_15 中断入口
 * PB5 和 PA7 分别对应 RFID_INT、SD_CD，同一次中断可以同时锁存两类事件。
 */
void EXTI4_15_IRQHandler(void)
{
    uint8_t event_flags = 0;

    if (__HAL_GPIO_EXTI_GET_IT(GPIO_PIN_5) != RESET) {
        __HAL_GPIO_EXTI_CLEAR_IT(GPIO_PIN_5);
        event_flags |= EVENT_IO_RFID_FLAG;
    }

    if (__HAL_GPIO_EXTI_GET_IT(GPIO_PIN_7) != RESET) {
        __HAL_GPIO_EXTI_CLEAR_IT(GPIO_PIN_7);
        event_flags |= EVENT_IO_SD_CARD_FLAG;
    }

    event_io_driver_latch(event_flags);
}
