#ifndef __STATUS_IO_DRIVER_H__
#define __STATUS_IO_DRIVER_H__

#include "py32_driver.h"

/**
 * 状态数字输入驱动初始化
 * 初始化 PC1 USB_IN、PA5 PWR_FULL、PA3 SW_IO 和 PB7 LCD_BL 输出。
 * 背光上电默认关闭，由开关机状态控制。
 */
void status_io_driver_init(void);

/**
 * 获取 USB 输入状态
 * @return 0 未检测到，1 检测到
 */
uint8_t status_io_driver_get_usb_in_status(void);

/**
 * 获取 PWR_FULL 原始电平
 * 当前按高电平表示充满处理，首板需要结合充电芯片实测确认。
 * @return 0 低电平，1 高电平
 */
uint8_t status_io_driver_get_power_full_level(void);

/**
 * 获取充电中状态
 * USB 插入时，PWR_FULL 低电平表示充电中，高电平表示充满。
 * @param usb_in_status 0 未插入 USB，1 已插入 USB
 * @return 0 未充电中或未插入 USB，1 充电中
 */
uint8_t status_io_driver_get_charging_status(uint8_t usb_in_status);

/**
 * 设置 ESP32 主控供电使能状态
 * PA3 SW_IO 高电平保持 ESP32 主控供电。
 * @param enable 0 不使能，1 使能
 */
void status_io_driver_set_esp32_enable(uint8_t enable);

/**
 * 设置屏幕背光开关
 * PB7 LCD_BL 高电平开启背光，低电平关闭，不使用 PWM 调光。
 * @param enable 0 关闭，1 开启
 */
void status_io_driver_set_backlight(uint8_t enable);

#endif
