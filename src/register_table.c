#include "register_table.h"
#include "Constant.h"
#include "event_io_driver.h"
#include "py32_driver.h"
#include <string.h>

#define REGISTER_EVENT_STATUS_OFFSET   3U
#define REGISTER_OUTPUT_CONTROL_OFFSET 4U
#define REGISTER_TEST_MODE_OFFSET      8U
#define REGISTER_KEY_STATUS_OFFSET     9U
#define REGISTER_KEY_EVENT_OFFSET      10U

static ext_mcu_register_image_t device_register_image;
static volatile uint8_t test_mode_request = 0;

/* 编译期确认结构体布局和对外寄存器长度一致。 */
typedef char ext_mcu_register_size_check[
    (sizeof(ext_mcu_snapshot_t) == DEVICE_REGISTER_COUNT) ? 1 : -1];

static uint32_t register_table_lock(void);
static void register_table_unlock(uint32_t primask);

/**
 * 进入寄存器表临界区
 * @return 进入前的 PRIMASK，用于按原状态恢复中断
 */
static uint32_t register_table_lock(void)
{
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    return primask;
}

/**
 * 退出寄存器表临界区
 * @param primask 进入临界区前保存的 PRIMASK
 */
static void register_table_unlock(uint32_t primask)
{
    if (primask == 0U) {
        __enable_irq();
    }
}

/**
 * 初始化设备寄存器表默认值
 */
void register_table_init(void)
{
    memset(&device_register_image, 0, sizeof(device_register_image));

    // 协议固定主版本在高 4bit、次版本在低 4bit。
    device_register_image.bytes[0] = (uint8_t)(((version[0] & 0x0FU) << 4U) | (version[1] & 0x0FU));
    device_register_image.snapshot.version_patch = version[2];
}

/**
 * 从指定地址读取寄存器
 */
uint8_t register_table_read(uint8_t start_address, uint8_t *data, uint8_t len)
{
    uint8_t read_len;
    uint32_t primask;

    if ((data == NULL) || (len == 0U) || (start_address >= DEVICE_REGISTER_COUNT)) {
        return 0;
    }

    read_len = DEVICE_REGISTER_COUNT - start_address;
    if (len < read_len) {
        read_len = len;
    }

    primask = register_table_lock();

    /*
     * 只有读取范围实际覆盖事件字节时才消费事件。
     * 先将锁存值放入寄存器快照供本次 memcpy 返回，再清除通知输出。
     */
    if ((start_address <= REGISTER_EVENT_STATUS_OFFSET) && (((uint16_t)start_address + read_len) > REGISTER_EVENT_STATUS_OFFSET)) {
        device_register_image.bytes[REGISTER_EVENT_STATUS_OFFSET] = event_io_driver_take_flags();
    }

    memcpy(data, &device_register_image.bytes[start_address], read_len);

    // 通知和按键明细分开消费，允许主控先读 0x03，再读 0x0A。
    if ((start_address <= REGISTER_KEY_EVENT_OFFSET) && (((uint16_t)start_address + read_len) > REGISTER_KEY_EVENT_OFFSET)) {
        device_register_image.bytes[REGISTER_KEY_EVENT_OFFSET] = 0;
    }

    // 若读取临界区结束前没有新事件，事件快照恢复为 0。
    device_register_image.bytes[REGISTER_EVENT_STATUS_OFFSET] = event_io_driver_get_flags();
    register_table_unlock(primask);

    return read_len;
}

/**
 * 从指定地址写入寄存器
 */
uint8_t register_table_write(uint8_t start_address, const uint8_t *data, uint8_t len)
{
    uint8_t write_len = 0;
    uint8_t current_address;
    uint32_t primask;

    if ((data == NULL) || (len == 0U) || (start_address >= DEVICE_REGISTER_COUNT)) {
        return 0;
    }

    primask = register_table_lock();
    while ((write_len < len) && (((uint16_t)start_address + write_len) < DEVICE_REGISTER_COUNT)) {
        current_address = start_address + write_len;

        if (current_address == REGISTER_OUTPUT_CONTROL_OFFSET) {
            device_register_image.bytes[REGISTER_OUTPUT_CONTROL_OFFSET] = data[write_len] & REGISTER_OUTPUT_VIBRATION_FLAG;
        } else if ((current_address == REGISTER_TEST_MODE_OFFSET) && (data[write_len] >= 1U) && (data[write_len] <= 2U)) {
            // 测试命令只锁存到内部请求，不回写寄存器快照。
            test_mode_request = data[write_len];
        }

        write_len++;
    }
    register_table_unlock(primask);

    return write_len;
}

/**
 * 刷新实时输入状态
 */
void register_table_update_input_status(uint8_t input_status)
{
    uint32_t primask = register_table_lock();

    device_register_image.bytes[2] = input_status;
    device_register_image.bytes[REGISTER_EVENT_STATUS_OFFSET] = event_io_driver_get_flags();

    register_table_unlock(primask);
}

/**
 * 刷新功能按键稳定状态
 */
void register_table_update_key_status(uint8_t key_status)
{
    uint32_t primask = register_table_lock();

    device_register_image.bytes[REGISTER_KEY_STATUS_OFFSET] = key_status & (REGISTER_KEY_A_FLAG | REGISTER_KEY_B_FLAG | REGISTER_KEY_AI_FLAG);

    register_table_unlock(primask);
}

/**
 * 锁存功能按键事件并通知主控，未读事件不被后来的事件覆盖
 */
uint8_t register_table_latch_key_event(uint8_t key_index, uint8_t key_event)
{
    uint8_t event_shift;
    uint8_t event_mask;
    uint32_t primask;

    if ((key_index >= 3U) || (key_event == 0U) || (key_event > 3U)) {
        return 0;
    }

    event_shift = key_index * 2U;
    event_mask = (uint8_t)(0x03U << event_shift);
    primask = register_table_lock();

    if ((device_register_image.bytes[REGISTER_KEY_EVENT_OFFSET] & event_mask) != 0U) {
        register_table_unlock(primask);
        return 0;
    }

    device_register_image.bytes[REGISTER_KEY_EVENT_OFFSET] |= (uint8_t)(key_event << event_shift);
    event_io_driver_latch(EVENT_IO_FUNCTION_KEY_FLAG);
    device_register_image.bytes[REGISTER_EVENT_STATUS_OFFSET] = event_io_driver_get_flags();

    register_table_unlock(primask);
    return 1;
}

/**
 * 刷新电池 ADC 原始值和百分比
 */
void register_table_update_battery_status(uint16_t battery_raw, uint8_t battery_percent)
{
    uint32_t primask = register_table_lock();

    device_register_image.snapshot.battery_raw = battery_raw;
    device_register_image.snapshot.battery_percent = battery_percent;

    register_table_unlock(primask);
}

/**
 * 获取主控写入的振动电机控制状态
 */
uint8_t register_table_get_vibration_state(void)
{
    return (device_register_image.bytes[REGISTER_OUTPUT_CONTROL_OFFSET] & REGISTER_OUTPUT_VIBRATION_FLAG) != 0U;
}

/**
 * 清除马达控制请求，防止关机前的请求在下次开机时重新生效
 */
void register_table_clear_vibration_state(void)
{
    uint32_t primask = register_table_lock();

    device_register_image.bytes[REGISTER_OUTPUT_CONTROL_OFFSET] &= (uint8_t)~REGISTER_OUTPUT_VIBRATION_FLAG;

    register_table_unlock(primask);
}

/**
 * 取出并清除待处理测试命令
 */
uint8_t register_table_take_test_mode_request(void)
{
    uint8_t request;
    uint32_t primask = register_table_lock();

    request = test_mode_request;
    test_mode_request = 0;

    register_table_unlock(primask);
    return request;
}
