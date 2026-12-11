#ifndef __KEY_DRIVER_H__
#define __KEY_DRIVER_H__

#include "py32_driver.h"

#define KEY_A_FLAG  (1 << 0)
#define KEY_B_FLAG  (1 << 1)
#define KEY_AI_FLAG (1 << 2)
#define KEY_SW_FLAG (1 << 3)

typedef enum {
    KEY_EVENT_INDEX_A = 0,
    KEY_EVENT_INDEX_B,
    KEY_EVENT_INDEX_AI,
    KEY_EVENT_INDEX_COUNT,
} Key_Event_Index;

typedef enum {
    KEY_EVENT_STATE_NONE = 0,
    KEY_EVENT_STATE_SINGLE_CLICK = 1,
    KEY_EVENT_STATE_DOUBLE_CLICK = 2,
    KEY_EVENT_STATE_LONG_PRESS = 3,
} Key_Event_State;

/**
 * 按键驱动初始化
 */
void key_driver_init(void);

/**
 * 按键扫描任务
 * 需要在主循环中每 1ms 调用一次
 */
void key_driver_scan_task(void);

/**
 * 获取寄存器上报使用的 10ms 连续按下状态标志位
 * 在 20ms 消抖后的稳定状态上执行连续采样，KEY_SW 由独立驱动处理
 *
 * bit0: A键
 * bit1: B键
 * bit2: AI键
 */
uint8_t key_driver_get_key_flag(void);

/**
 * 获取指定按键消抖后的稳定按下状态，不消费按键事件
 * 初始化时返回当时采样的状态，供上电恢复入口使用
 * @param key_index A/B/AI 按键索引
 * @return 0 松开或索引无效，1 按下
 */
uint8_t key_driver_get_pressed_state(uint8_t key_index);

/**
 * 获取指定按键当前原始按下状态，不等待消抖，也不消费事件
 * 供上电恢复入口确认 A 是否已松开，避免使用初始化时的单次采样锁存恢复
 * @param key_index A/B/AI 按键索引
 * @return 0 松开或索引无效，1 按下
 */
uint8_t key_driver_get_raw_pressed_state(uint8_t key_index);

/**
 * 获取指定按键当前挂起的事件
 * @param key_index 仅支持 A/B/AI 三个事件按键
 * @return 0 无事件，1 单击，2 双击，3 长按
 */
uint8_t key_driver_get_key_event(uint8_t key_index);

/**
 * 清除指定按键当前挂起的事件
 * @param key_index 仅支持 A/B/AI 三个事件按键
 */
void key_driver_clear_key_event(uint8_t key_index);

#endif
