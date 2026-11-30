#ifndef __BATTERY_DRIVER_H__
#define __BATTERY_DRIVER_H__

#include "py32_driver.h"

/**
 * 电池 ADC 驱动初始化
 * PA6 对应 ADC_BAT，仅初始化电池采样使用的 ADC 外设。
 */
void battery_driver_init(void);

/**
 * 获取电池检测原始 ADC 值
 * @return 电池 ADC 原始值
 */
uint16_t battery_driver_get_value(void);

/**
 * 获取电池原始值和稳定后的电量百分比
 * @param charging_status 0 未处于充电中，不允许百分比回升；1 充电中，允许上升或下降
 * @param battery_raw 输出电池 ADC 原始值，可以为 NULL
 * @param battery_percent 输出 0~100 百分比，可以为 NULL
 */
void battery_driver_get_level(uint8_t charging_status, uint16_t *battery_raw, uint8_t *battery_percent);

#endif
