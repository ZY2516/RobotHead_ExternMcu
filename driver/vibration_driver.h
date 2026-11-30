#ifndef __VIBRATION_DRIVER_H__
#define __VIBRATION_DRIVER_H__

#include "py32_driver.h"

/**
 * 振动电机驱动初始化
 * PA1 上电默认输出低电平，保持振动电机关闭。
 */
void vibration_driver_init(void);

/**
 * 设置振动电机状态
 * @param enabled 0 关闭，非 0 开启
 */
void vibration_driver_set(uint8_t enabled);

/**
 * 获取当前振动电机输出状态
 * @return 0 已关闭，1 已开启
 */
uint8_t vibration_driver_get(void);

#endif
