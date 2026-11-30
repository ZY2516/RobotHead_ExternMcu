#ifndef __REGISTER_TABLE_H__
#define __REGISTER_TABLE_H__

#include <stdint.h>

/* 固定对外暴露 9 字节，不依赖不同编译器计算出的 sizeof。 */
#define DEVICE_REGISTER_COUNT 9U

/* 0x02 实时输入状态位定义。 */
#define REGISTER_INPUT_USB_FLAG       0x01U
#define REGISTER_INPUT_CHARGING_FLAG  0x02U
#define REGISTER_INPUT_POWER_KEY_FLAG 0x04U
#define REGISTER_INPUT_RFID_FLAG      0x08U
#define REGISTER_INPUT_TOUCH_FLAG     0x10U
#define REGISTER_INPUT_SD_CD_FLAG     0x20U
#define REGISTER_INPUT_POWER_ON_FLAG  0x40U

/* 0x04 输出控制位定义。 */
#define REGISTER_OUTPUT_VIBRATION_FLAG 0x01U

/**
 * 扩展 MCU 对外寄存器快照
 *
 * 0x00：主版本号高 4bit，次版本号低 4bit
 * 0x01：修订版本号
 * 0x02：实时输入状态
 * 0x03：事件标志，读取包含该字节的区间后自动清除并拉低 EXT_I2C_INT
 * 0x04：输出控制，当前 bit0 控制振动电机
 * 0x05：电池百分比
 * 0x06：ADC_BAT 原始值低字节
 * 0x07：ADC_BAT 原始值高字节
 * 0x08：测试命令，写 1 触发 RGB 测试，写 2 请求关机
 */
typedef struct __attribute__((packed)) {
    uint8_t version_minor : 4;
    uint8_t version_major : 4;
    uint8_t version_patch;

    uint8_t usb_connected : 1;
    uint8_t charging : 1;
    uint8_t power_key_pressed : 1;
    uint8_t rfid_level : 1;
    uint8_t touch_level : 1;
    uint8_t sd_card_level : 1;
    uint8_t power_on : 1;
    uint8_t input_reserved : 1;

    uint8_t rfid_changed : 1;
    uint8_t touch_changed : 1;
    uint8_t sd_card_changed : 1;
    uint8_t power_key_changed : 1;
    uint8_t usb_changed : 1;
    uint8_t charging_changed : 1;
    uint8_t power_state_changed : 1;
    uint8_t event_reserved : 1;

    uint8_t vibration_enabled : 1;
    uint8_t output_reserved : 7;

    uint8_t battery_percent;
    uint16_t battery_raw;
    uint8_t test_mode;
} ext_mcu_snapshot_t;

typedef union {
    ext_mcu_snapshot_t snapshot;
    uint8_t bytes[DEVICE_REGISTER_COUNT];
} ext_mcu_register_image_t;

/**
 * 初始化设备寄存器表默认值
 */
void register_table_init(void);

/**
 * 从指定地址读取寄存器
 * 读操作覆盖 0x03 事件字节时，先返回当前事件，再自动清除事件和 EXT_I2C_INT。
 * @param start_address 起始地址
 * @param data 输出缓冲区
 * @param len 请求读取长度
 * @return 实际读取长度
 */
uint8_t register_table_read(uint8_t start_address, uint8_t *data, uint8_t len);

/**
 * 从指定地址写入寄存器
 * 所有合法地址均计为已处理，仅输出控制和测试命令会产生作用。
 * @param start_address 起始地址
 * @param data 输入缓冲区
 * @param len 请求写入长度
 * @return 实际处理长度
 */
uint8_t register_table_write(uint8_t start_address, const uint8_t *data, uint8_t len);

/**
 * 刷新 0x02 实时输入状态
 * @param input_status REGISTER_INPUT_*_FLAG 位图
 */
void register_table_update_input_status(uint8_t input_status);

/**
 * 刷新电池 ADC 原始值和百分比
 * @param battery_raw ADC_BAT 原始值
 * @param battery_percent 0~100 电量百分比
 */
void register_table_update_battery_status(uint16_t battery_raw, uint8_t battery_percent);

/**
 * 获取主控写入的振动电机控制状态
 * @return 0 关闭，1 开启
 */
uint8_t register_table_get_vibration_state(void);

/**
 * 取出并清除待处理测试命令
 * @return 0 无请求，1 RGB 测试，2 请求关机
 */
uint8_t register_table_take_test_mode_request(void);

#endif
