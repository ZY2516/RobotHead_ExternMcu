
#ifndef __CONSTANT_H__
#define __CONSTANT_H__

#include <stdint.h>

#define FRAME_HEAD_FIRST  0xFF
#define FRAME_HEAD_SECOND 0xF9

/**
 * 调试阶段开关
 * 1: 调试阶段，PA2 不处理，改由 PA4 输出高电平给 ESP32 主控使能
 * 0: 正式阶段，PA2 由 KEY_SW 稳定状态驱动供电使能，PA4 恢复为 KEY_SW 输入
 */
#define EXTERN_MCU_DEBUG_STAGE 0

/* 电池 ADC 原始值低电阈值，低于或等于该值按 0% 处理。 */
#define EXTERN_MCU_BATTERY_RAW_EMPTY       3486U
/* 电池 ADC 原始值满电阈值，高于或等于该值按 100% 处理。 */
#define EXTERN_MCU_BATTERY_RAW_FULL        3900U
/* 电量百分比上升最小变化间隔，充电中每次最多上升 1%。 */
#define EXTERN_MCU_BATTERY_PERCENT_RISE_HOLD_MS 3000U
/* 电量百分比下降最小变化间隔，每次最多下降 1%。 */
#define EXTERN_MCU_BATTERY_PERCENT_FALL_HOLD_MS 6000U
/* 上电初期快速累计平均时间，用于避开 ADC 前几次采样偏差。 */
#define EXTERN_MCU_BATTERY_STARTUP_AVG_MS  2000U
/* 电池 ADC IIR 滤波强度，值越大百分比变化越平滑。 */
#define EXTERN_MCU_BATTERY_FILTER_SHIFT    4U

/* 电量达到该百分比及以上时，充电完成显示绿灯常亮。 */
#define EXTERN_MCU_LED_BATTERY_FULL_PERCENT 95U
/* 电量达到该百分比及以上时，基础电量灯显示绿灯。 */
#define EXTERN_MCU_LED_BATTERY_GREEN_PERCENT 50U
/* 电量低于该百分比时，基础电量灯按低电红灯闪烁。 */
#define EXTERN_MCU_LED_BATTERY_LOW_PERCENT  10U
/* 开机充电时，电量低于该百分比显示红灯，否则 20%~49% 显示黄灯。 */
#define EXTERN_MCU_LED_ON_CHARGE_RED_PERCENT 20U
/* 低电红灯闪烁半周期，250ms 翻转一次为 2Hz 闪烁。 */
#define EXTERN_MCU_LED_LOW_BLINK_HALF_MS    250U
/* 关机充电红灯呼吸周期。 */
#define EXTERN_MCU_LED_CHARGE_BREATH_CYCLE_MS 2000U
/* 呼吸波形两端死区，避免极低占空比产生肉眼可见的零星闪点。 */
#define EXTERN_MCU_LED_CHARGE_BREATH_EDGE_DEADBAND 20U
/* 工厂 LED 测试保持时间，写 0x06 bit7=1 后红绿灯同时亮 5 秒。 */
#define EXTERN_MCU_LED_FACTORY_TEST_HOLD_MS 5000U
/* 开机充电时正常显示持续时间。 */
#define EXTERN_MCU_LED_ON_CHARGE_SHOW_MS    5000U
/* 开机充电时熄灭提示持续时间。 */
#define EXTERN_MCU_LED_ON_CHARGE_OFF_MS     1000U
/* 非充电开关机确认提示灯持续时间。 */
#define EXTERN_MCU_LED_POWER_NOTICE_MS      500U

static const uint8_t version[3] = {1, 1, 5};

#endif
