#ifndef __VIBRATION_DRIVER_H__
#define __VIBRATION_DRIVER_H__

#include "py32_driver.h"

/**
 * 振动电机驱动初始化
 * 开启 EXTERN_MCU_SWD_PIN_REUSE_ENABLED 后，PA2 上电默认输出低电平。
 * 关闭业务复用时不访问 PA2，保留 SWCLK 下载和调试功能。
 * A 键恢复入口已生效时，同样保留 SWCLK，不初始化马达输出。
 */
void vibration_driver_init(void);

/**
 * 设置振动电机状态
 * SWD 引脚业务复用关闭或 A 键恢复后忽略开启请求，不操作 SWCLK 引脚。
 * @param enabled 0 关闭，非 0 开启
 */
void vibration_driver_set(uint8_t enabled);

/**
 * 获取当前振动电机输出状态
 * @return 0 软件禁用或已关闭，1 已开启
 */
uint8_t vibration_driver_get(void);

#endif
