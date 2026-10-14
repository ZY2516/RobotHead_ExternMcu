#include "register_table.h"
#include "Constant.h"
#include "py32_driver.h"
#include <string.h>

#define REGISTER_KEY_STATUS_OFFSET   1U
#define REGISTER_POWER_STATUS_OFFSET 2U
#define REGISTER_TEST_MODE_OFFSET    3U
#define REGISTER_KEY_STATUS_MASK     0xF0U
#define REGISTER_USB_CONNECTED_FLAG  0x01U
#define REGISTER_CHARGING_FLAG       0x02U
#define REGISTER_POWER_ON_FLAG       0x04U
#define REGISTER_POWER_RESET_FLAG    0x08U
#define REGISTER_MOTOR_MASK          0xF0U

static ext_mcu_register_image_t device_register_image;
static volatile uint8_t test_mode_request = 0;

static uint32_t register_table_lock(void)
{
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    return primask;
}

static void register_table_unlock(uint32_t primask)
{
    if (primask == 0U) {
        __enable_irq();
    }
}

void register_table_init(void)
{
    memset(&device_register_image, 0, DEVICE_REGISTER_COUNT);
    device_register_image.snapshot.version_major = version[0];
    device_register_image.snapshot.version_minor = version[1];
    device_register_image.snapshot.version_patch = version[2];
}

uint8_t register_table_read(uint8_t start_address, uint8_t *data, uint8_t len)
{
    uint8_t read_len;

    if ((data == NULL) || (len == 0U) || (start_address >= DEVICE_REGISTER_COUNT)) {
        return 0;
    }

    read_len = DEVICE_REGISTER_COUNT - start_address;
    if (len < read_len) {
        read_len = len;
    }

    memcpy(data, &device_register_image.bytes[start_address], read_len);

    if ((start_address <= REGISTER_POWER_STATUS_OFFSET) &&
        (((uint16_t)start_address + read_len) > REGISTER_POWER_STATUS_OFFSET)) {
        device_register_image.bytes[REGISTER_POWER_STATUS_OFFSET] &= (uint8_t)~REGISTER_POWER_RESET_FLAG;
    }

    return read_len;
}

uint8_t register_table_write(uint8_t start_address, const uint8_t *data, uint8_t len)
{
    uint8_t write_len;
    uint8_t current_address;

    if ((data == NULL) || (len == 0U) || (start_address >= DEVICE_REGISTER_COUNT)) {
        return 0;
    }

    write_len = 0;
    while ((write_len < len) && ((uint16_t)start_address + write_len < DEVICE_REGISTER_COUNT)) {
        current_address = start_address + write_len;

        if (current_address == REGISTER_POWER_STATUS_OFFSET) {
            device_register_image.bytes[current_address] =
                (device_register_image.bytes[current_address] & (uint8_t)~REGISTER_MOTOR_MASK) |
                (data[write_len] & REGISTER_MOTOR_MASK);
        } else if ((current_address == REGISTER_TEST_MODE_OFFSET) &&
                   (data[write_len] >= 1U) && (data[write_len] <= 2U)) {
            test_mode_request = data[write_len];
        }

        write_len++;
    }

    return write_len;
}

void register_table_update_key_status(uint8_t key_flag)
{
    device_register_image.bytes[REGISTER_KEY_STATUS_OFFSET] =
        (device_register_image.bytes[REGISTER_KEY_STATUS_OFFSET] & (uint8_t)~REGISTER_KEY_STATUS_MASK) |
        ((key_flag & 0x0FU) << 4);
}

void register_table_update_charge_status(uint8_t usb_in_status, uint8_t charging_status)
{
    uint32_t primask = register_table_lock();
    uint8_t status_value = device_register_image.bytes[REGISTER_POWER_STATUS_OFFSET] &
                           (uint8_t)~(REGISTER_USB_CONNECTED_FLAG | REGISTER_CHARGING_FLAG);

    if (usb_in_status) {
        status_value |= REGISTER_USB_CONNECTED_FLAG;
        if (charging_status) {
            status_value |= REGISTER_CHARGING_FLAG;
        }
    }
    device_register_image.bytes[REGISTER_POWER_STATUS_OFFSET] = status_value;

    register_table_unlock(primask);
}

void register_table_update_power_status(uint8_t power_on)
{
    uint32_t primask = register_table_lock();
    if (power_on) {
        device_register_image.bytes[REGISTER_POWER_STATUS_OFFSET] |= REGISTER_POWER_ON_FLAG;
    } else {
        device_register_image.bytes[REGISTER_POWER_STATUS_OFFSET] &= (uint8_t)~REGISTER_POWER_ON_FLAG;
    }
    register_table_unlock(primask);
}

void register_table_latch_power_reset(void)
{
    uint32_t primask = register_table_lock();
    device_register_image.bytes[REGISTER_POWER_STATUS_OFFSET] |= REGISTER_POWER_RESET_FLAG;
    register_table_unlock(primask);
}

void register_table_update_sensor_status(uint16_t light_value, uint8_t battery_percent)
{
    uint8_t level;
    uint32_t primask;

    if (battery_percent == 0U) {
        level = 0;
    } else if (battery_percent <= 25U) {
        level = 1;
    } else if (battery_percent <= 50U) {
        level = 2;
    } else if (battery_percent <= 75U) {
        level = 3;
    } else {
        level = 4;
    }

    primask = register_table_lock();
    device_register_image.snapshot.battery_level = level;
    device_register_image.snapshot.light_raw = light_value & 0x0FFFU;
    device_register_image.snapshot.battery_percent = battery_percent;
    register_table_unlock(primask);
}

uint8_t register_table_get_power_mask(void)
{
    return (device_register_image.bytes[REGISTER_POWER_STATUS_OFFSET] & REGISTER_MOTOR_MASK) >> 4;
}

uint8_t register_table_take_test_mode_request(void)
{
    uint8_t request;
    uint32_t primask = register_table_lock();

    request = test_mode_request;
    test_mode_request = 0;

    register_table_unlock(primask);
    return request;
}
