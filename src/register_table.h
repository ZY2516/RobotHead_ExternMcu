#ifndef __REGISTER_TABLE_H__
#define __REGISTER_TABLE_H__

#include <stdint.h>

/* 固定对外暴露 7 字节，不依赖不同编译器计算出的 sizeof。 */
#define DEVICE_REGISTER_COUNT 7U

typedef struct __attribute__((packed)) {
    uint8_t version_major : 4;
    uint8_t version_minor : 4;
    uint8_t version_patch : 4;

    uint8_t button_a_pressed : 1;
    uint8_t button_b_pressed : 1;
    uint8_t button_c_pressed : 1;
    uint8_t button_power_pressed : 1;

    uint8_t usb_connected : 1;
    uint8_t charging : 1;
    uint8_t power_on : 1;
    uint8_t power_reset : 1;

    uint8_t motor_power_on_1 : 1;
    uint8_t motor_power_on_2 : 1;
    uint8_t motor_power_on_3 : 1;
    uint8_t motor_power_on_4 : 1;

    uint8_t test_mode;            /* 0 无操作，1 触发黄灯测试，2 触发关机，3~255 保留。 */
    uint16_t battery_level : 4;   /* 0~4 有效，5~15 保留。 */
    uint16_t light_raw : 12;      /* 12 位光敏 ADC 滤波值。 */
    uint8_t battery_percent;      /* 0~100 电量百分比，101~255 保留。 */
} ext_mcu_snapshot_t;

typedef union {
    ext_mcu_snapshot_t snapshot;
    uint8_t bytes[DEVICE_REGISTER_COUNT];
} ext_mcu_register_image_t;

void register_table_init(void);

/* 读操作覆盖 power_reset 所在字节时，先返回当前值，再自动清零。 */
uint8_t register_table_read(uint8_t start_address, uint8_t *data, uint8_t len);

/* 所有合法地址均计为已处理，仅电机控制位和 test_mode=1/2 会产生作用。 */
uint8_t register_table_write(uint8_t start_address, const uint8_t *data, uint8_t len);

void register_table_update_key_status(uint8_t key_flag);
void register_table_update_charge_status(uint8_t usb_in_status, uint8_t charging_status);
void register_table_update_power_status(uint8_t power_on);
void register_table_latch_power_reset(void);
void register_table_update_sensor_status(uint16_t light_value, uint8_t battery_percent);

uint8_t register_table_get_power_mask(void);
uint8_t register_table_take_test_mode_request(void);

#endif
