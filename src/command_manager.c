#include "command_manager.h"
#include "i2c_driver.h"
#include "register_table.h"
#include "Constant.h"
#if EXTERN_MCU_RGB_LED_ENABLED
#include "rgb_led_driver.h"
#endif
#include <string.h>

#define i2c_handler_register(cmd) register_i2c_data_handler(cmd, _##cmd##_handler)
#if EXTERN_MCU_BOOT_ENABLED
#define BOOT_START_ADDRESS FLASH_BASE
#define BOOT_FLAG_PAGE_ADDRESS (FLASH_END + 1UL - FLASH_PAGE_SIZE)
#define BOOT_ENTER_FLAG_MAGIC 0x99999999UL
#endif
#define COMMAND_REPLY_BUF_SIZE I2C_DRIVER_TX_BUF_SIZE
#define COMMAND_REPLY_STATUS_OK 0x00
#define COMMAND_REPLY_STATUS_PARTIAL 0x01
#define COMMAND_REPLY_STATUS_ERR 0xFF

#if EXTERN_MCU_BOOT_ENABLED
typedef union
{
    uint32_t words[FLASH_PAGE_SIZE / sizeof(uint32_t)];
    uint8_t bytes[FLASH_PAGE_SIZE];
} Boot_Flag_Page_Buffer;

typedef void (*boot_entry_t)(void);

static Boot_Flag_Page_Buffer boot_flag_page_buffer;
static uint8_t boot_request_pending = 0;

static uint8_t command_manager_set_boot_flag(void);
static void command_manager_jump_to_boot(void);
#endif

/**
 * 按统一帧格式封装并写入 I2C 返回缓存
 * @param command 指令字
 * @param reply_data 返回 payload 指针
 * @param reply_len 返回 payload 长度
 */
static void command_manager_set_reply_data(uint8_t command, const uint8_t *reply_data, uint8_t reply_len)
{
    uint8_t frame_len;
    uint8_t reply_buf[COMMAND_REPLY_BUF_SIZE];

    if ((uint16_t)reply_len + 4 > COMMAND_REPLY_BUF_SIZE) {
        reply_len = COMMAND_REPLY_BUF_SIZE - 4;
    }

    frame_len = reply_len + 4;

    reply_buf[0] = FRAME_HEAD_FIRST;
    reply_buf[1] = FRAME_HEAD_SECOND;
    reply_buf[2] = command;
    reply_buf[3] = reply_len;

    if (reply_len > 0) {
        memcpy(reply_buf + 4, reply_data, reply_len);
    }

    i2c_driver_set_reply_data(reply_buf, frame_len);
}

/**
 * 注册命令处理器
 * 当前注册寄存器读写和旧版版本兼容指令；Boot 功能开启后再注册 0x99。
 */
void command_manager_init(void)
{
    i2c_handler_register(0x00);
    i2c_handler_register(0x01);
    i2c_handler_register(0x02);
    i2c_handler_register(0x10);
#if EXTERN_MCU_BOOT_ENABLED
    i2c_handler_register(0x99);
#endif
}

void command_manager_boot_task(void)
{
#if EXTERN_MCU_BOOT_ENABLED
    if (!boot_request_pending) {
        return;
    }

    command_manager_jump_to_boot();
#endif
}

/**
 * 处理 0x00 指令，返回寄存器总长度
 * @param param 输入参数，当前未使用
 * @param param_len 输入参数长度，当前未使用
 */
void _0x00_handler(uint8_t *param, uint8_t param_len)
{
    uint8_t reply_data[1];

    (void)param;
    (void)param_len;

    reply_data[0] = DEVICE_REGISTER_COUNT;
    command_manager_set_reply_data(0x00, reply_data, sizeof(reply_data));
}

/**
 * 处理 0x01 指令，按起始地址和长度读取寄存器
 * @param param [0] 起始地址 [1] 读取长度
 * @param param_len 参数长度
 */
void _0x01_handler(uint8_t *param, uint8_t param_len)
{
    uint8_t reply_data[DEVICE_REGISTER_COUNT + 2];
    uint8_t start_address = 0;
    uint8_t read_len = 0;

    if (param_len >= 2) {
        start_address = param[0];
        read_len = register_table_read(start_address, reply_data + 2, param[1]);
    }

    reply_data[0] = start_address;
    reply_data[1] = read_len;
    command_manager_set_reply_data(0x01, reply_data, read_len + 2);
}

/**
 * 处理 0x02 指令，按起始地址和长度写入寄存器
 * @param param [0] 起始地址 [1] 写入长度 [2...] 寄存器数据
 * @param param_len 参数长度
 */
void _0x02_handler(uint8_t *param, uint8_t param_len)
{
    uint8_t reply_data[3];
    uint8_t start_address = 0;
    uint8_t request_len = 0;
    uint8_t write_len = 0;

    reply_data[0] = COMMAND_REPLY_STATUS_ERR;
    reply_data[1] = 0;
    reply_data[2] = 0;

    if (param_len >= 2) {
        start_address = param[0];
        request_len = param[1];

        reply_data[1] = start_address;

        // 先确认长度字段完整，再相减比较，避免 254/255 加 2 后截断溢出。
        if (request_len <= (param_len - 2U)) {
            write_len = register_table_write(start_address, param + 2, request_len);
            reply_data[2] = write_len;

            if (write_len == request_len) {
                reply_data[0] = COMMAND_REPLY_STATUS_OK;
            } else if (write_len > 0) {
                reply_data[0] = COMMAND_REPLY_STATUS_PARTIAL;
            }
        }
    }

    command_manager_set_reply_data(0x02, reply_data, sizeof(reply_data));
}

/**
 * 处理 0x10 指令，兼容旧主控直接读取三字节版本号
 * @param param 输入参数，当前未使用
 * @param param_len 输入参数长度，当前未使用
 */
void _0x10_handler(uint8_t *param, uint8_t param_len)
{
    uint8_t reply_data[3];

    (void)param;
    (void)param_len;

    reply_data[0] = version[0];
    reply_data[1] = version[1];
    reply_data[2] = version[2];
    command_manager_set_reply_data(0x10, reply_data, sizeof(reply_data));
}

#if EXTERN_MCU_BOOT_ENABLED
void _0x99_handler(uint8_t *param, uint8_t param_len)
{
    (void)param;
    (void)param_len;

    if (command_manager_set_boot_flag() == COMMAND_REPLY_STATUS_OK) {
        boot_request_pending = 1;
    }
}

static uint8_t command_manager_set_boot_flag(void)
{
    FLASH_EraseInitTypeDef erase_init;
    uint32_t page_error = 0;
    HAL_StatusTypeDef status;

    memset(&boot_flag_page_buffer, 0xFF, sizeof(boot_flag_page_buffer));
    boot_flag_page_buffer.words[0] = BOOT_ENTER_FLAG_MAGIC;

    memset(&erase_init, 0, sizeof(erase_init));
    erase_init.TypeErase = FLASH_TYPEERASE_PAGEERASE;
    erase_init.PageAddress = BOOT_FLAG_PAGE_ADDRESS;
    erase_init.NbPages = 1;

    status = HAL_FLASH_Unlock();
    if (status != HAL_OK) {
        return COMMAND_REPLY_STATUS_ERR;
    }

    status = HAL_FLASHEx_Erase(&erase_init, &page_error);
    if (status == HAL_OK) {
        status = HAL_FLASH_PageProgram(BOOT_FLAG_PAGE_ADDRESS, boot_flag_page_buffer.words);
    }

    HAL_FLASH_Lock();
    return (status == HAL_OK) ? COMMAND_REPLY_STATUS_OK : COMMAND_REPLY_STATUS_ERR;
}

/**
 * 延时应答完成后直接跳转到 Boot
 * 采用向量表跳转方式，避免系统复位导致 SW_IO 自锁掉电
 */
static void command_manager_jump_to_boot(void)
{
    uint32_t stack_top = *(__IO uint32_t *)BOOT_START_ADDRESS;
    uint32_t reset_handler = *(__IO uint32_t *)(BOOT_START_ADDRESS + 4U);
    boot_entry_t boot_entry;

    if (((stack_top & 0x2FFE0000UL) != 0x20000000UL) || ((reset_handler & 0x01U) == 0U)) {
        APP_ErrorHandler(2, 3);
    }

    boot_entry = (boot_entry_t)(uintptr_t)reset_handler;
    i2c_driver_deinit();
#if EXTERN_MCU_RGB_LED_ENABLED
    rgb_led_driver_deinit();
#endif
    __disable_irq();
    SCB->VTOR = BOOT_START_ADDRESS;
    __set_MSP(stack_top);
    boot_entry();
}
#endif
