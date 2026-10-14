#ifndef __RG_LED_DRIVER_H__
#define __RG_LED_DRIVER_H__

#include "py32_driver.h"

#define RG_LED_MODE_OFF    0
#define RG_LED_MODE_RED    1
#define RG_LED_MODE_GREEN  2
#define RG_LED_MODE_YELLOW 3
#define RG_LED_MODE_RED_BREATH 4

#define RG_LED_PWM_DUTY_MAX 1000U

/**
 * 红绿双色电源灯驱动初始化
 */
void rg_led_driver_init(void);

/**
 * 释放红灯软件 PWM 定时器和中断。
 */
void rg_led_driver_deinit(void);

/**
 * 设置双色灯显示模式
 */
void rg_led_driver_set(uint8_t led_mode);

/**
 * 设置红灯软件 PWM 呼吸亮度，duty 范围 0~RG_LED_PWM_DUTY_MAX。
 */
void rg_led_driver_set_red_breath(uint16_t duty);

/**
 * 获取当前双色灯模式
 */
uint8_t rg_led_driver_get_mode(void);

#endif
