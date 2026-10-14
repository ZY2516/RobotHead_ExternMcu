#ifndef __COMMAND_MANAGER__
#define __COMMAND_MANAGER__

#include <stdint.h>

/**
 * 指令管理器初始化
 */
void command_manager_init(void);

/**
 * Boot 进入请求处理任务
 * 检测到 Boot 请求后立即跳转到 Boot
 */
void command_manager_boot_task(void);

/**
 * 0x00 寄存器信息读取
 * 返回数据：
 * [0] 寄存器总长度
 */
void _0x00_handler(uint8_t *param, uint8_t param_len);

/**
 * 0x01 读取寄存器
 * 参数：
 * [0] 起始寄存器地址
 * [1] 读取长度
 * 返回数据：
 * [0] 实际起始寄存器地址
 * [1] 实际读取长度
 * [2...] 寄存器内容
 */
void _0x01_handler(uint8_t *param, uint8_t param_len);

/**
 * 0x02 写入寄存器
 * 参数：
 * [0] 起始寄存器地址
 * [1] 写入长度
 * [2...] 寄存器数据
 * 返回数据：
 * [0] 写入状态 0x00-成功 0x01-部分成功 0xFF-失败
 * [1] 实际起始寄存器地址
 * [2] 实际写入长度
 */
void _0x02_handler(uint8_t *param, uint8_t param_len);

/**
 * 0x10 兼容旧主控的版本号读取
 * 返回数据：
 * [0] 版本号 Major
 * [1] 版本号 Minor
 * [2] 版本号 Patch
 */
void _0x10_handler(uint8_t *param, uint8_t param_len);

/**
 * 0x99 请求进入 Boot
 * 接收到后只负责立标志并触发跳转，不再返回应答数据
 */
void _0x99_handler(uint8_t *param, uint8_t param_len);
#endif
