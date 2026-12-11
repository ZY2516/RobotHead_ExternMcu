#include "status_io_driver.h"

#define POWER_FULL_SET_DEBOUNCE_MS   1000U
#define POWER_FULL_CLEAR_DEBOUNCE_MS 50U

static uint8_t power_full_initialized = 0;
static uint8_t power_full_raw_state = 0;
static uint8_t power_full_stable_state = 0;
static uint32_t power_full_last_raw_change_tick = 0;

/**
 * 读取 PWR_FULL 原始电平
 * @return 0 低电平，1 高电平
 */
static uint8_t status_io_driver_read_power_full_raw_state(void)
{
    return HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_5) == GPIO_PIN_SET;
}

/**
 * 状态数字输入驱动初始化
 * 初始化 PC1 USB_IN、PA5 PWR_FULL、PA3 SW_IO 和 PB7 LCD_BL 输出。
 */
void status_io_driver_init(void)
{
    GPIO_InitTypeDef GPIO_InitStruct;

    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();

    GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;

    // PC0 已悬空，不再作为 USB_IN 使用，也不修改其复位功能配置。
    GPIO_InitStruct.Pin = GPIO_PIN_1;
    HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);

    GPIO_InitStruct.Pin = GPIO_PIN_5;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    // 先写目标电平再切换为输出，避免 SW_IO 上电时出现低脉冲。
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_3, status_io_driver_get_usb_in_status() ? GPIO_PIN_RESET : GPIO_PIN_SET);
    GPIO_InitStruct.Pin = GPIO_PIN_3;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    // 背光上电默认关闭，先写低电平再切换为输出，避免未确认开机时闪屏。
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_7, GPIO_PIN_RESET);
    GPIO_InitStruct.Pin = GPIO_PIN_7;
    HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);
}

/**
 * 获取 USB 输入状态
 * @return 0 未检测到，1 检测到
 */
uint8_t status_io_driver_get_usb_in_status(void)
{
    return HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_1) == GPIO_PIN_SET;
}

/**
 * 获取 PWR_FULL 原始电平
 * @return 0 低电平，1 高电平
 */
uint8_t status_io_driver_get_power_full_level(void)
{
    return status_io_driver_read_power_full_raw_state();
}

/**
 * 获取充电中状态
 * USB 插入时，PWR_FULL 低电平表示充电中，高电平表示充满。
 * @param usb_in_status 0 未插入 USB，1 已插入 USB
 * @return 0 未充电中或未插入 USB，1 充电中
 */
uint8_t status_io_driver_get_charging_status(uint8_t usb_in_status)
{
    uint32_t now = HAL_GetTick();
    uint8_t current_raw_state;
    uint32_t debounce_ms;

    if (!usb_in_status) {
        power_full_initialized = 0;
        power_full_raw_state = 0;
        power_full_stable_state = 0;
        power_full_last_raw_change_tick = now;
        return 0;
    }

    current_raw_state = status_io_driver_read_power_full_raw_state();

    if (!power_full_initialized) {
        power_full_initialized = 1;
        power_full_raw_state = current_raw_state;
        power_full_stable_state = current_raw_state;
        power_full_last_raw_change_tick = now;
        return !power_full_stable_state;
    }

    if (current_raw_state != power_full_raw_state) {
        power_full_raw_state = current_raw_state;
        power_full_last_raw_change_tick = now;
    }

    debounce_ms = current_raw_state ? POWER_FULL_SET_DEBOUNCE_MS : POWER_FULL_CLEAR_DEBOUNCE_MS;
    if ((current_raw_state != power_full_stable_state) && ((uint32_t)(now - power_full_last_raw_change_tick) >= debounce_ms)) {
        power_full_stable_state = current_raw_state;
    }

    // PWR_FULL 高表示充满；USB 已接入且未充满时视为充电中。
    return !power_full_stable_state;
}

/**
 * 设置 ESP32 主控供电使能状态
 * PA3 SW_IO 高电平保持 ESP32 主控供电。
 * @param enable 0 不使能，1 使能
 */
void status_io_driver_set_esp32_enable(uint8_t enable)
{
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_3, enable ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

/**
 * 设置屏幕背光开关
 * PB7 LCD_BL 高电平开启背光，低电平关闭，不使用 PWM 调光。
 * @param enable 0 关闭，1 开启
 */
void status_io_driver_set_backlight(uint8_t enable)
{
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_7, enable ? GPIO_PIN_SET : GPIO_PIN_RESET);
}
