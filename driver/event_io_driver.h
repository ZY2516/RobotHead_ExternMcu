#ifndef __EVENT_IO_DRIVER_H__
#define __EVENT_IO_DRIVER_H__

#include "py32_driver.h"

#define EVENT_IO_RFID_FLAG        0x01U
#define EVENT_IO_TOUCH_FLAG       0x02U
#define EVENT_IO_SD_CARD_FLAG     0x04U
#define EVENT_IO_POWER_KEY_FLAG   0x08U
#define EVENT_IO_USB_FLAG         0x10U
#define EVENT_IO_CHARGING_FLAG    0x20U
#define EVENT_IO_POWER_STATE_FLAG 0x40U

/* EXT_I2C_INT 高电平表示存在尚未被主控读取的事件。 */
#define EVENT_IO_NOTIFY_ACTIVE_LEVEL GPIO_PIN_SET
#define EVENT_IO_NOTIFY_IDLE_LEVEL   GPIO_PIN_RESET

/**
 * 事件输入和主控通知引脚初始化
 * PB5/PB2/PA7 分别监测 RFID、触摸和 SD 卡状态变化；PB7 输出 EXT_I2C_INT。
 */
void event_io_driver_init(void);

/**
 * 获取 RFID_INT 当前电平
 * @return 0 低电平，1 高电平
 */
uint8_t event_io_driver_get_rfid_level(void);

/**
 * 获取 TOUCH_INT 当前电平
 * @return 0 低电平，1 高电平
 */
uint8_t event_io_driver_get_touch_level(void);

/**
 * 获取 SD_CD 当前电平
 * @return 0 低电平，1 高电平
 */
uint8_t event_io_driver_get_sd_cd_level(void);

/**
 * 锁存待处理事件并拉高 EXT_I2C_INT
 * @param event_flags 需要锁存的 EVENT_IO_*_FLAG 位图
 */
void event_io_driver_latch(uint8_t event_flags);

/**
 * 获取当前待处理事件，不清除事件和 EXT_I2C_INT
 * @return EVENT_IO_*_FLAG 位图
 */
uint8_t event_io_driver_get_flags(void);

/**
 * 取出并清除全部待处理事件
 * 清除完成后同步拉低 EXT_I2C_INT，通知主控本轮事件已经消费。
 * @return 清除前的 EVENT_IO_*_FLAG 位图
 */
uint8_t event_io_driver_take_flags(void);

#endif
