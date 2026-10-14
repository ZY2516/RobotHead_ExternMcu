#ifndef __KEY_SW_DRIVER_H__
#define __KEY_SW_DRIVER_H__

#include "py32_driver.h"

#define KEY_SW_EVENT_NONE      0
#define KEY_SW_EVENT_RESET     1
#define KEY_SW_EVENT_POWER_ON  2
#define KEY_SW_EVENT_POWER_OFF 3

/**
 * KEY_SW 驱动初始化
 * 调试阶段将 PA4 直接配置为高电平输出
 * 正式阶段将 PA4 配置为输入，并默认保持 ESP32 主控使能
 */
void key_sw_driver_init(void);

/**
 * KEY_SW 周期任务
 * 需要在主循环中每 1ms 调用一次，用于短按复位、300ms 开机和 1.5 秒关机判定
 */
void key_sw_driver_task(void);

/**
 * 获取寄存器上报使用的 KEY_SW 10ms 连续按下状态
 * @return 0 松开或窗口内存在抖动，1 连续按下
 */
uint8_t key_sw_driver_get_key_state(void);

/**
 * 获取 ESP32 主控供电使能状态
 * @return 0 不使能，1 使能
 */
uint8_t key_sw_driver_get_esp32_enable_state(void);

/**
 * 获取 KEY_SW 300ms 开机是否已经确认
 * @return 0 未确认或已关机，1 已确认开机
 */
uint8_t key_sw_driver_get_power_on_confirmed_state(void);

/**
 * 获取 KEY_SW 当前挂起的事件
 * @return 0 无事件，1 短按复位，2 300ms开机，3 1.5秒关机
 */
uint8_t key_sw_driver_get_key_event(void);

/**
 * 清除 KEY_SW 当前挂起的事件
 */
void key_sw_driver_clear_key_event(void);

/**
 * 强制关闭 ESP32 主控使能，并锁存一次关机事件
 */
void key_sw_driver_force_power_off(void);

#endif
