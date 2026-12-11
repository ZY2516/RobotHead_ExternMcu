
#ifndef __CONSTANT_H__
#define __CONSTANT_H__

#include <stdint.h>

#define FRAME_HEAD_FIRST  0xFF
#define FRAME_HEAD_SECOND 0xF9

/**
 * Boot 功能开关
 * 当前硬件功能调试阶段置 0，程序从 0x08000000 正常启动。
 * 后续恢复 Boot 时，还需要同步恢复 App 链接地址和烧录布局。
 */
#define EXTERN_MCU_BOOT_ENABLED 0

/**
 * RGB 功能开关
 * 新硬件暂不使用 RGB，置 0 时停用灯效、灯驱动和工厂 RGB 测试。
 * 保留原有代码和寄存器布局，开关机供电保持计时不受此开关影响。
 */
#define EXTERN_MCU_RGB_LED_ENABLED 0

/**
 * SWD 引脚业务复用开关
 * 置 0 时保留 PB6 SWDIO 和 PA2 SWCLK，方便反复烧录和在线调试。
 * 置 1 时 PB6 输出 EXT_I2C_INT、PA2 输出 VIB_MOT，运行后会占用 SWD。
 * 关闭时仍采集和锁存事件，主控可通过 I2C 轮询读取；马达保持软件禁用。
 * 开启时可在上电前按住 A 并持续 1 秒保留 SWD，或运行中长按 A 恢复 SWD，直到下次复位。
 */
#ifndef EXTERN_MCU_SWD_PIN_REUSE_ENABLED
#define EXTERN_MCU_SWD_PIN_REUSE_ENABLED 1
#endif
// 上电恢复判定期间先保留 SWD；A 连续按下满 1 秒才锁存，提前松开则启用业务输出。
#define EXTERN_MCU_SWD_STARTUP_HOLD_MS 1000U
// 运行中 A 键消抖确认后持续按住的 SWD 恢复时间，不改变普通按键长按事件阈值。
#define EXTERN_MCU_SWD_RECOVERY_HOLD_MS 2000U

/**
 * 单节锂电池电量估算参数
 * 满充电压 4.2V，空电端暂按 3.0V；区间内沿用线性百分比估算。
 * R45/R58 均为 10kΩ，ADC_BAT 为电池电压的 1/2，12 位 ADC 参考电压按 VCCA 3.3V 计算。
 * ADC 原始值 = 电池电压 / 2 / 3.3V * 4095，阈值取四舍五入后的整数。
 * 实板参考电压或分压电阻有偏差时，需要按实测 ADC 值校准阈值。
 */
/* 电池约 3.0V 对应的 ADC 低电阈值，低于或等于该值按 0% 处理。 */
#define EXTERN_MCU_BATTERY_RAW_EMPTY       1861U
/* 电池约 4.2V 对应的 ADC 满电阈值，高于或等于该值按 100% 处理。 */
#define EXTERN_MCU_BATTERY_RAW_FULL        2606U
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
/* 工厂 RGB 测试保持时间，写测试命令 1 后两颗 RGB 灯显示黄色 5 秒。 */
#define EXTERN_MCU_LED_FACTORY_TEST_HOLD_MS 5000U
/* 开机充电时正常显示持续时间。 */
#define EXTERN_MCU_LED_ON_CHARGE_SHOW_MS    5000U
/* 开机充电时熄灭提示持续时间。 */
#define EXTERN_MCU_LED_ON_CHARGE_OFF_MS     1000U
/* 非充电开关机确认提示灯持续时间。 */
#define EXTERN_MCU_LED_POWER_NOTICE_MS      500U

static const uint8_t version[3] = {1, 0, 0};

#endif
