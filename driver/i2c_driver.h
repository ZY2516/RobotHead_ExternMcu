#ifndef __I2C_DRIVER_H__
#define __I2C_DRIVER_H__

#include "py32_driver.h"

/**
 * I2C 收发缓存长度
 * 当前协议只用于寄存器访问，实际报文很短：
 * 1. 读取全部寄存器时，返回帧长度远小于 64 字节
 * 2. 写寄存器时，单帧也只会覆盖少量连续地址
 * 因此这里保留 64 字节即可，避免在 3KB RAM 设备上浪费静态内存。
 */
#define I2C_DRIVER_RX_BUF_SIZE 64
#define I2C_DRIVER_TX_BUF_SIZE 64

/**
 * I2C 数据处理回调
 * @param i2c_data 指向 payload 数据
 * @param i2c_data_len payload 长度
 */
typedef void (*I2C_Data_Handler)(uint8_t *i2c_data, uint8_t i2c_data_len);

/**
 * I2C 从机驱动初始化
 */
void i2c_driver_init(void);

/**
 * I2C 从机驱动反初始化
 * 进入 Boot 前释放 I2C 外设和中断占用
 */
void i2c_driver_deinit(void);

/**
 * I2C数据处理器注册
 * @param i2c_command I2C指令
 * @param handler I2C数据处理处回调
 */
void register_i2c_data_handler(uint8_t i2c_command, I2C_Data_Handler handler);

/**
 * 设置I2C返回数据
 * @param data 数据指针
 * @param len 数据长度
 */
void i2c_driver_set_reply_data(const uint8_t *data, uint8_t len);

#endif
