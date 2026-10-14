#ifndef __KEY_DRIVER_H__
#define __KEY_DRIVER_H__

#include "py32_driver.h"

#define KEY_A_FLAG  (1 << 0)
#define KEY_B_FLAG  (1 << 1)
#define KEY_C_FLAG  (1 << 2)
#define KEY_SW_FLAG (1 << 3)

typedef enum {
    KEY_EVENT_INDEX_A = 0,
    KEY_EVENT_INDEX_B,
    KEY_EVENT_INDEX_C,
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
 * 该驱动仅返回 A/B/C 三个按键状态，KEY_SW 由独立驱动处理
 *
 * bit0: A键
 * bit1: B键
 * bit2: C键
 */
uint8_t key_driver_get_key_flag(void);

/**
 * 获取指定按键当前挂起的事件
 * @param key_index 仅支持 A/B/C 三个事件按键
 * @return 0 无事件，1 单击，2 双击，3 长按
 */
uint8_t key_driver_get_key_event(uint8_t key_index);

/**
 * 清除指定按键当前挂起的事件
 * @param key_index 仅支持 A/B/C 三个事件按键
 */
void key_driver_clear_key_event(uint8_t key_index);

#endif
