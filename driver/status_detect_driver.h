#ifndef __STATUS_DETECT_DRIVER_H__
#define __STATUS_DETECT_DRIVER_H__

#include "py32_driver.h"

/**
 * ADC 状态检测驱动初始化
 * 仅初始化光敏和电池采样相关 ADC 外设
 */
void status_detect_driver_init(void);

/**
 * 光敏 ADC 1ms 分散采样任务
 */
void status_detect_driver_light_sample_task(void);

/**
 * 获取光敏平均滤波 ADC 值
 */
uint16_t status_detect_driver_get_light_value(void);

/**
 * 获取电池检测原始 ADC 值
 */
uint16_t status_detect_driver_get_battery_value(void);

/**
 * 获取电池原始值和稳定后的电量百分比
 * @param charging_status 0 未处于充电中，不允许百分比回升；1 充电中，允许上升或下降
 * @param battery_raw 输出电池 ADC 原始值
 * @param battery_percent 输出 0~100 百分比
 */
void status_detect_driver_get_battery_level(uint8_t charging_status, uint16_t *battery_raw, uint8_t *battery_percent);

#endif
