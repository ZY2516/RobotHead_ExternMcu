#include "status_io_driver.h"
#include "Constant.h"

#define CHARGING_STATUS_SET_DEBOUNCE_MS   50U
#define CHARGING_STATUS_CLEAR_DEBOUNCE_MS 1000U

static uint8_t charging_status_initialized = 0;
static uint8_t charging_status_raw_state = 0;
static uint8_t charging_status_stable_state = 0;
static uint32_t charging_status_last_raw_change_tick = 0;

static uint8_t status_io_driver_read_charging_raw_state(void)
{
    return HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_5) == GPIO_PIN_SET;
}

/**
 * 状态数字输入驱动初始化
 * 初始化 USB_IN、CHK_CHARG_SUEEECESS1 和 PA2 主控使能输出
 * 正式阶段上电后立即将 PA2 拉高，保持 ESP32 主控供电
 */
void status_io_driver_init(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();

    GPIO_InitTypeDef GPIO_InitStruct;
    GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;

    GPIO_InitStruct.Pin = GPIO_PIN_5;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

#if !EXTERN_MCU_DEBUG_STAGE
    GPIO_InitStruct.Pin = GPIO_PIN_6;
    HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

    GPIO_InitStruct.Pin = GPIO_PIN_2;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_2, status_io_driver_get_usb_in_status() ? GPIO_PIN_RESET : GPIO_PIN_SET);
#endif
}

/**
 * 获取 USB 输入状态
 * @return 0 未检测到，1 检测到
 */
uint8_t status_io_driver_get_usb_in_status(void)
{
#if !EXTERN_MCU_DEBUG_STAGE
    return HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_6) == GPIO_PIN_SET;
#else
    return 0;
#endif
}

/**
 * 获取充电中状态
 * USB 插入时，CHK_CHARG_SUEEECESS1 高电平表示充电中，低电平表示充满。
 * @param usb_in_status 0 未插入 USB，1 已插入 USB
 * @return 0 未充电中或未插入 USB，1 充电中
 */
uint8_t status_io_driver_get_charging_status(uint8_t usb_in_status)
{
    uint32_t now = HAL_GetTick();
    uint8_t current_raw_state;
    uint32_t debounce_ms;

    if (!usb_in_status) {
        charging_status_initialized = 0;
        charging_status_raw_state = 0;
        charging_status_stable_state = 0;
        charging_status_last_raw_change_tick = now;
        return 0;
    }

    current_raw_state = status_io_driver_read_charging_raw_state();

    if (!charging_status_initialized) {
        charging_status_initialized = 1;
        charging_status_raw_state = current_raw_state;
        charging_status_stable_state = current_raw_state;
        charging_status_last_raw_change_tick = now;
        return charging_status_stable_state;
    }

    if (current_raw_state != charging_status_raw_state) {
        charging_status_raw_state = current_raw_state;
        charging_status_last_raw_change_tick = now;
    }

    debounce_ms = current_raw_state ? CHARGING_STATUS_SET_DEBOUNCE_MS : CHARGING_STATUS_CLEAR_DEBOUNCE_MS;
    if ((current_raw_state != charging_status_stable_state) && ((uint32_t)(now - charging_status_last_raw_change_tick) >= debounce_ms)) {
        charging_status_stable_state = current_raw_state;
    }

    return charging_status_stable_state;
}

/**
 * 设置 ESP32 主控供电使能状态
 * 正式阶段直接输出 PA2 电平
 * @param enable 0 不使能，1 使能
 */
void status_io_driver_set_esp32_enable(uint8_t enable)
{
#if !EXTERN_MCU_DEBUG_STAGE
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_2, enable ? GPIO_PIN_SET : GPIO_PIN_RESET);
#else
    (void)enable;
#endif
}
