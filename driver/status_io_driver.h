#ifndef __STATUS_IO_DRIVER_H__
#define __STATUS_IO_DRIVER_H__

#include "py32_driver.h"

/**
 * 状态数字输入驱动初始化
 * 初始化 USB_IN、CHK_CHARG_SUEEECESS1 和 PA2 主控使能输出
 */
void status_io_driver_init(void);

/**
 * 获取 USB 输入状态
 * 注：PB6 与 SWD 复用，启用该检测后会占用该引脚
 * @return 0 未检测到，1 检测到
 */
uint8_t status_io_driver_get_usb_in_status(void);

/**
 * 获取充电中状态
 * USB 插入时，CHK_CHARG_SUEEECESS1 高电平表示充电中，低电平表示充满。
 * @param usb_in_status 0 未插入 USB，1 已插入 USB
 * @return 0 未充电中或未插入 USB，1 充电中
 */
uint8_t status_io_driver_get_charging_status(uint8_t usb_in_status);

/**
 * 设置 ESP32 主控供电使能状态
 * 正式阶段直接控制 PA2 输出电平
 * 调试阶段该接口不处理
 * @param enable 0 不使能，1 使能
 */
void status_io_driver_set_esp32_enable(uint8_t enable);

#endif
