#ifndef __SWD_RECOVERY_DRIVER_H__
#define __SWD_RECOVERY_DRIVER_H__

#include "py32_driver.h"

/**
 * 初始化 SWD 恢复入口
 * 必须在功能按键初始化后、事件通知和马达初始化前调用
 * 先保留 SWD，由周期任务确认 A 连续按下 1 秒才锁存，提前松开则允许业务复用
 */
void swd_recovery_driver_init(void);

/**
 * 扫描上电 1 秒确认及运行中的 A 键长按恢复请求
 * 在每次按键消抖扫描后调用，恢复后锁存到下次复位
 * 上电判定结束允许业务复用时，应用层需补初始化通知和马达输出
 */
void swd_recovery_driver_task(void);

/**
 * 获取 SWD 保留状态
 * @return 1 上电判定中、保留或已恢复 SWD，禁止业务驱动访问 PB6/PA2；0 允许业务复用
 */
uint8_t swd_recovery_driver_is_active(void);

#endif
