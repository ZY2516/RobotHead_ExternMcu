#include "key_driver.h"

#define KEY_DEBOUNCE_MS           20
#define KEY_LONG_PRESS_MS         1000
#define KEY_DOUBLE_CLICK_GAP_MS   300
#define KEY_REGISTER_FILTER_COUNT 10U
#define KEY_INPUT_MASK            (KEY_A_FLAG | KEY_B_FLAG | KEY_AI_FLAG)

typedef struct
{
    GPIO_TypeDef *gpio_group;
    uint16_t gpio_pin;
    uint8_t key_flag;
} Key_GPIO_Info;

typedef struct
{
    uint8_t raw_state;
    uint8_t stable_state;
    uint8_t event_latch;
    uint8_t click_count;
    uint8_t long_press_reported;
    uint32_t last_raw_change_tick;
    uint32_t press_tick;
    uint32_t release_tick;
} Key_Runtime_Info;

static const Key_GPIO_Info key_gpio_list[] = {
    {GPIOB, GPIO_PIN_0, KEY_A_FLAG},  // PCB A 按键位置实际连接 PB0
    {GPIOB, GPIO_PIN_1, KEY_B_FLAG},  // PCB B 按键位置实际连接 PB1
    {GPIOA, GPIO_PIN_1, KEY_AI_FLAG}, // PCB AI 按键位置实际连接 PA1，PB2 保留触摸中断
};
static Key_Runtime_Info key_runtime_list[sizeof(key_gpio_list) / sizeof(key_gpio_list[0])];
static uint8_t key_register_window_mask = KEY_INPUT_MASK;
static uint8_t key_register_state = 0;
static uint8_t key_register_sample_count = 0;

/**
 * 读取单个按键原始电平状态
 * @param index 按键索引
 * @return 0 松开，1 按下
 */
static uint8_t key_driver_read_raw_state(uint8_t index)
{
    // A/B/AI 按键按下接地，因此低电平表示按下。
    return HAL_GPIO_ReadPin(key_gpio_list[index].gpio_group, key_gpio_list[index].gpio_pin) == GPIO_PIN_RESET;
}

/**
 * 尝试为指定按键锁存一个新事件
 * 仅当当前没有未消费事件时才会写入
 * @param index 按键索引
 * @param event_state 事件状态
 */
static void key_driver_latch_event(uint8_t index, uint8_t event_state)
{
    if (index >= KEY_EVENT_INDEX_COUNT || event_state == KEY_EVENT_STATE_NONE) {
        return;
    }

    if (key_runtime_list[index].event_latch == KEY_EVENT_STATE_NONE) {
        key_runtime_list[index].event_latch = event_state;
    }
}

/**
 * 根据已经消抖完成的稳定状态更新按键事件
 * @param index 按键索引
 * @param now 当前系统 Tick
 */
static void key_driver_update_event_state(uint8_t index, uint32_t now)
{
    Key_Runtime_Info *runtime;

    if (index >= KEY_EVENT_INDEX_COUNT) {
        return;
    }

    runtime = &key_runtime_list[index];

    if (runtime->stable_state) {
        if ((!runtime->long_press_reported) && ((uint32_t)(now - runtime->press_tick) >= KEY_LONG_PRESS_MS)) {
            runtime->long_press_reported = 1;
            runtime->click_count = 0;
            key_driver_latch_event(index, KEY_EVENT_STATE_LONG_PRESS);
        }
        return;
    }

    if ((runtime->click_count == 1) && ((uint32_t)(now - runtime->release_tick) >= KEY_DOUBLE_CLICK_GAP_MS)) {
        runtime->click_count = 0;
        key_driver_latch_event(index, KEY_EVENT_STATE_SINGLE_CLICK);
    }
}

/**
 * 初始化 A/B/AI 三个按键输入引脚
 * PB0/PB1/PA1 启用片内上拉，按下接地，松开为高电平
 */
void key_driver_init(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();

    GPIO_InitTypeDef GPIO_InitStruct;
    GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
    GPIO_InitStruct.Pull = GPIO_PULLUP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;

    for (uint8_t i = 0; i < sizeof(key_gpio_list) / sizeof(key_gpio_list[0]); i++) {
        uint8_t current_state;

        GPIO_InitStruct.Pin = key_gpio_list[i].gpio_pin;
        HAL_GPIO_Init(key_gpio_list[i].gpio_group, &GPIO_InitStruct);

        current_state = key_driver_read_raw_state(i);
        key_runtime_list[i].raw_state = current_state;
        key_runtime_list[i].stable_state = current_state;
        key_runtime_list[i].event_latch = KEY_EVENT_STATE_NONE;
        key_runtime_list[i].click_count = 0;
        key_runtime_list[i].long_press_reported = 0;
        key_runtime_list[i].last_raw_change_tick = HAL_GetTick();
        key_runtime_list[i].press_tick = HAL_GetTick();
        key_runtime_list[i].release_tick = HAL_GetTick();
    }

    key_register_window_mask = KEY_INPUT_MASK;
    key_register_state = 0;
    key_register_sample_count = 0;
}

/**
 * 读取按键原始电平并更新消抖后的稳定状态与事件
 * 该函数需要按 1ms 周期调用
 */
void key_driver_scan_task(void)
{
    uint32_t now = HAL_GetTick();
    uint8_t current_register_mask = 0;

    for (uint8_t i = 0; i < sizeof(key_gpio_list) / sizeof(key_gpio_list[0]); i++) {
        uint8_t current_raw_state = key_driver_read_raw_state(i);

        // 未消费事件保持锁存，只有上报成功后才由应用层清除。

        if (current_raw_state != key_runtime_list[i].raw_state) {
            key_runtime_list[i].raw_state = current_raw_state;
            key_runtime_list[i].last_raw_change_tick = now;
        }

        if ((current_raw_state != key_runtime_list[i].stable_state) && ((uint32_t)(now - key_runtime_list[i].last_raw_change_tick) >= KEY_DEBOUNCE_MS)) {
            key_runtime_list[i].stable_state = current_raw_state;

            if (current_raw_state) {
                key_runtime_list[i].press_tick = now;
                key_runtime_list[i].long_press_reported = 0;
            } else if (i < KEY_EVENT_INDEX_COUNT) {
                if (key_runtime_list[i].long_press_reported) {
                    key_runtime_list[i].long_press_reported = 0;
                    key_runtime_list[i].click_count = 0;
                } else if ((key_runtime_list[i].click_count == 1) && ((uint32_t)(now - key_runtime_list[i].release_tick) < KEY_DOUBLE_CLICK_GAP_MS)) {
                    key_runtime_list[i].click_count = 0;
                    key_driver_latch_event(i, KEY_EVENT_STATE_DOUBLE_CLICK);
                } else {
                    key_runtime_list[i].click_count = 1;
                    key_runtime_list[i].release_tick = now;
                }
            }
        }

        key_driver_update_event_state(i, now);

        if (key_runtime_list[i].stable_state) {
            current_register_mask |= key_gpio_list[i].key_flag;
        }
    }

    if (key_register_sample_count == 0U) {
        key_register_window_mask = KEY_INPUT_MASK;
    }
    key_register_window_mask &= current_register_mask;
    key_register_sample_count++;
    if (key_register_sample_count >= KEY_REGISTER_FILTER_COUNT) {
        key_register_state = key_register_window_mask;
        key_register_sample_count = 0;
    }
}

/**
 * 获取寄存器上报使用的消抖后 10ms 连续按下状态。
 * 任意一次稳定状态为松开，该按键在本窗口内都上报 0。
 * @return bit0~bit2 分别对应 A/B/AI，1 表示连续按下
 */
uint8_t key_driver_get_key_flag(void)
{
    return key_register_state;
}

/**
 * 获取指定按键消抖后的稳定按下状态，不消费按键事件
 */
uint8_t key_driver_get_pressed_state(uint8_t key_index)
{
    if (key_index >= KEY_EVENT_INDEX_COUNT) {
        return 0;
    }

    return key_runtime_list[key_index].stable_state;
}

/**
 * 获取指定按键当前原始按下状态，不等待消抖，也不消费事件
 */
uint8_t key_driver_get_raw_pressed_state(uint8_t key_index)
{
    if (key_index >= KEY_EVENT_INDEX_COUNT) {
        return 0;
    }

    return key_driver_read_raw_state(key_index);
}

/**
 * 获取指定按键当前挂起的事件值
 * @param key_index 仅支持 A/B/AI 三个事件按键
 * @return 0 无事件，1 单击，2 双击，3 长按
 */
uint8_t key_driver_get_key_event(uint8_t key_index)
{
    if (key_index >= KEY_EVENT_INDEX_COUNT) {
        return KEY_EVENT_STATE_NONE;
    }

    return key_runtime_list[key_index].event_latch;
}

/**
 * 清除指定按键当前挂起的事件
 * @param key_index 仅支持 A/B/AI 三个事件按键
 */
void key_driver_clear_key_event(uint8_t key_index)
{
    if (key_index >= KEY_EVENT_INDEX_COUNT) {
        return;
    }

    key_runtime_list[key_index].event_latch = KEY_EVENT_STATE_NONE;
}
