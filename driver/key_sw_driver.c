#include "key_sw_driver.h"
#include "Constant.h"
#include "status_io_driver.h"

#define KEY_SW_DEBOUNCE_MS            20U
#define KEY_SW_POWER_ON_PRESS_MS      300U
#define KEY_SW_POWER_OFF_PRESS_MS     1500U
#define KEY_SW_REGISTER_FILTER_COUNT  10U

static uint8_t key_sw_raw_state = 0;
static uint8_t key_sw_stable_state = 0;
static uint8_t key_sw_event_latch = KEY_SW_EVENT_NONE;
static uint8_t key_sw_long_press_reported = 0;
static uint8_t key_sw_ignore_release_once = 0;
static uint8_t key_sw_startup_press_pending = 0;
static uint8_t key_sw_power_on_confirmed = 0;
static uint32_t key_sw_last_raw_change_tick = 0;
static uint32_t key_sw_press_tick = 0;
static uint8_t key_sw_esp32_enable_latched = 0;
static uint8_t key_sw_wait_release_after_shutdown = 0;
static uint8_t key_sw_register_window_pressed = 1;
static uint8_t key_sw_register_state = 0;
static uint8_t key_sw_register_sample_count = 0;

static void key_sw_driver_latch_event(uint8_t event_state)
{
    if (event_state == KEY_SW_EVENT_NONE) {
        return;
    }

    if ((key_sw_event_latch == KEY_SW_EVENT_NONE) || (event_state == KEY_SW_EVENT_POWER_ON) || (event_state == KEY_SW_EVENT_POWER_OFF)) {
        key_sw_event_latch = event_state;
    }
}

/**
 * 读取 KEY_SW 原始电平状态
 * @return 0 松开，1 按下
 */
static uint8_t key_sw_driver_read_raw_state(void)
{
    return HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_4) == GPIO_PIN_SET;
}

/**
 * KEY_SW 驱动初始化
 * 调试阶段直接拉高 PA4 给 ESP32 主控使能
 * 正式阶段配置为输入，并默认保持 ESP32 主控使能
 */
void key_sw_driver_init(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();

    GPIO_InitTypeDef GPIO_InitStruct;

#if EXTERN_MCU_DEBUG_STAGE
    GPIO_InitStruct.Pin = GPIO_PIN_4;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_SET);
#else
    uint8_t usb_in_status;

    GPIO_InitStruct.Pin = GPIO_PIN_4;
    GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
    GPIO_InitStruct.Pull = GPIO_PULLDOWN;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    key_sw_raw_state = key_sw_driver_read_raw_state();
    key_sw_stable_state = key_sw_raw_state;
    usb_in_status = status_io_driver_get_usb_in_status();
    key_sw_event_latch = KEY_SW_EVENT_NONE;
    key_sw_long_press_reported = 0;
    key_sw_ignore_release_once = key_sw_stable_state ? 1 : 0;
    key_sw_startup_press_pending = key_sw_stable_state ? 1 : 0;
    key_sw_power_on_confirmed = ((!usb_in_status) && (!key_sw_stable_state)) ? 1 : 0;
    key_sw_last_raw_change_tick = HAL_GetTick();
    key_sw_press_tick = HAL_GetTick();
    /*
     * 上电按住 KEY_SW 时由按键硬件直接导通供电，PA2 暂不使能。
     * 只有未插 USB 且启动时按键未按下，才按运行中复位场景恢复供电锁存。
     */
    key_sw_esp32_enable_latched = ((!usb_in_status) && (!key_sw_stable_state)) ? 1 : 0;
    key_sw_wait_release_after_shutdown = 0;
    key_sw_register_window_pressed = 1;
    key_sw_register_state = 0;
    key_sw_register_sample_count = 0;
#endif
}

/**
 * KEY_SW 周期任务
 * 正式阶段执行消抖、短按复位、300ms 开机和 1.5 秒关机逻辑
 */
void key_sw_driver_task(void)
{
#if !EXTERN_MCU_DEBUG_STAGE
    uint32_t now = HAL_GetTick();
    uint8_t current_raw_state = key_sw_driver_read_raw_state();
    uint32_t power_press_ms;

    if (key_sw_register_sample_count == 0U) {
        key_sw_register_window_pressed = 1;
    }
    if (!current_raw_state) {
        key_sw_register_window_pressed = 0;
    }
    key_sw_register_sample_count++;
    if (key_sw_register_sample_count >= KEY_SW_REGISTER_FILTER_COUNT) {
        key_sw_register_state = key_sw_register_window_pressed;
        key_sw_register_sample_count = 0;
    }

    if (current_raw_state != key_sw_raw_state) {
        key_sw_raw_state = current_raw_state;
        key_sw_last_raw_change_tick = now;
    }

    if ((current_raw_state != key_sw_stable_state) && ((uint32_t)(now - key_sw_last_raw_change_tick) >= KEY_SW_DEBOUNCE_MS)) {
        key_sw_stable_state = current_raw_state;

        if (key_sw_stable_state) {
            key_sw_press_tick = now;
            key_sw_long_press_reported = 0;
            key_sw_wait_release_after_shutdown = 0;
            key_sw_startup_press_pending = 0;
        } else {
            if (key_sw_ignore_release_once) {
                if (key_sw_startup_press_pending) {
                    /*
                     * 上电按住 KEY_SW 但未满 300ms 就松手，视为无效开机。
                     * 这里只取消 PA2 自锁供电，不上报短按复位事件。
                     */
                    key_sw_esp32_enable_latched = 0;
                    key_sw_power_on_confirmed = 0;
                }
                key_sw_ignore_release_once = 0;
                key_sw_long_press_reported = 0;
                key_sw_startup_press_pending = 0;
            } else if (key_sw_long_press_reported) {
                key_sw_long_press_reported = 0;
            } else {
                if (key_sw_esp32_enable_latched && key_sw_power_on_confirmed) {
                    key_sw_driver_latch_event(KEY_SW_EVENT_RESET);
                }
            }

            key_sw_wait_release_after_shutdown = 0;
        }
    }

    power_press_ms = (key_sw_startup_press_pending || (!key_sw_esp32_enable_latched)) ?
                     KEY_SW_POWER_ON_PRESS_MS : KEY_SW_POWER_OFF_PRESS_MS;

    if (key_sw_stable_state && (!key_sw_long_press_reported) && (!key_sw_wait_release_after_shutdown) && ((uint32_t)(now - key_sw_press_tick) >= power_press_ms)) {
        /*
         * 关机状态按住 300ms 开机，已开机状态按住 1.5 秒关机：
         * - 已关机但 USB 供电仍在时，按住 300ms 从关机充电切回开机充电；
         * - 按键上电首次按住 300ms 后拉高 PA2，并锁存开机事件；
         * - 已开机状态下按住 1.5 秒进入关机。
         */
        if (key_sw_startup_press_pending) {
            key_sw_esp32_enable_latched = 1;
            key_sw_driver_latch_event(KEY_SW_EVENT_POWER_ON);
            key_sw_ignore_release_once = 0;
            key_sw_startup_press_pending = 0;
            key_sw_power_on_confirmed = 1;
        } else if (!key_sw_esp32_enable_latched) {
            key_sw_esp32_enable_latched = 1;
            key_sw_power_on_confirmed = 1;
            key_sw_driver_latch_event(KEY_SW_EVENT_POWER_ON);
        } else {
            key_sw_esp32_enable_latched = 0;
            key_sw_wait_release_after_shutdown = 1;
            key_sw_power_on_confirmed = 0;
            key_sw_driver_latch_event(KEY_SW_EVENT_POWER_OFF);
        }
        key_sw_long_press_reported = 1;
    }
#endif
}

/**
 * 获取寄存器上报使用的 KEY_SW 10ms 连续按下状态
 * @return 0 松开或窗口内存在抖动，1 连续按下
 */
uint8_t key_sw_driver_get_key_state(void)
{
#if !EXTERN_MCU_DEBUG_STAGE
    return key_sw_register_state;
#else
    return 0;
#endif
}

uint8_t key_sw_driver_get_key_event(void)
{
#if !EXTERN_MCU_DEBUG_STAGE
    return key_sw_event_latch;
#else
    return KEY_SW_EVENT_NONE;
#endif
}

void key_sw_driver_clear_key_event(void)
{
#if !EXTERN_MCU_DEBUG_STAGE
    key_sw_event_latch = KEY_SW_EVENT_NONE;
#endif
}

/**
 * 强制关闭 ESP32 主控使能，并锁存一次关机事件
 */
void key_sw_driver_force_power_off(void)
{
#if !EXTERN_MCU_DEBUG_STAGE
    key_sw_esp32_enable_latched = 0;
    key_sw_power_on_confirmed = 0;
    key_sw_wait_release_after_shutdown = 1;
    key_sw_driver_latch_event(KEY_SW_EVENT_POWER_OFF);
#endif
}

/**
 * 获取 ESP32 主控供电使能状态
 * @return 0 不使能，1 使能
 */
uint8_t key_sw_driver_get_esp32_enable_state(void)
{
#if !EXTERN_MCU_DEBUG_STAGE
    return key_sw_esp32_enable_latched;
#else
    return 0;
#endif
}

/**
 * 获取 KEY_SW 300ms 开机是否已经确认。
 * 非充电时 LED 需要等开机确认后才进入普通电量显示。
 * @return 0 未确认或已关机，1 已确认开机
 */
uint8_t key_sw_driver_get_power_on_confirmed_state(void)
{
#if !EXTERN_MCU_DEBUG_STAGE
    return key_sw_power_on_confirmed;
#else
    return 1;
#endif
}
