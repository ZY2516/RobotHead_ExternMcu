#ifndef __WATCHDOG_DRIVER_H__
#define __WATCHDOG_DRIVER_H__

#include "py32_driver.h"

#ifndef EXTERN_MCU_WATCHDOG_ENABLE
#define EXTERN_MCU_WATCHDOG_ENABLE 1
#endif

/* IWDG 采用 32 分频时，3072 个 LSI 计数约为 3 秒。 */
#ifndef EXTERN_MCU_WATCHDOG_RELOAD_VALUE
#define EXTERN_MCU_WATCHDOG_RELOAD_VALUE 3072U
#endif

/**
 * 初始化独立看门狗
 * 超时时间约 3 秒，启动后只能通过复位停止
 */
void watchdog_driver_init(void);

/**
 * 喂独立看门狗
 * 只应在主循环正常返回后调用，避免任务卡死时仍被误喂狗
 */
void watchdog_driver_feed(void);

#endif
