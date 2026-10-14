#ifndef __POWER_DRIVER_H__
#define __POWER_DRIVER_H__

#include "py32_driver.h"

#define POWER_CHANNEL_ALL 0xFF

/**
 * 电源控制驱动初始化
 */
void power_driver_init(void);

/**
 * 设置单路电源状态
 * @param channel 通道号 0~3
 * @param state 电平状态 0关 1开
 */
void power_driver_set(uint8_t channel, uint8_t state);

/**
 * 按位写入四路电源状态
 * bit0~bit3 对应 M1~M4
 */
void power_driver_write_mask(uint8_t power_mask);

/**
 * 获取当前四路电源状态
 */
uint8_t power_driver_get_mask(void);

#endif
