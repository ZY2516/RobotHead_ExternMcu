#include "py32_driver.h"
#include "i2c_driver.h"
#include "command_manager.h"
#include "Constant.h"
#include "key_driver.h"
#include "key_sw_driver.h"
#include "power_driver.h"
#include "rg_led_driver.h"
#include "register_table.h"
#include "status_detect_driver.h"
#include "status_io_driver.h"
#include "task_manager.h"
#include "watchdog_driver.h"

#define APP_START_ADDRESS 0x08002000UL

/**
 * 获取当前系统毫秒时间戳
 */
static uint64_t app_timestamp_ms_getter(void);
/**
 * 扫描按键并刷新按下状态与 KEY_SW 事件状态
 */
static void app_key_register_update_task(void);
/**
 * 采集非按键输入信号并刷新寄存器状态位
 */
static void app_input_register_update_task(void);
/**
 * 应用输出任务：
 * 电机仍按寄存器控制，LED 按电量/充电状态机自动控制。
 */
static void app_output_register_apply_task(void);
typedef enum {
    APP_LED_STATE_NORMAL = 0,
    APP_LED_STATE_NORMAL_LOW,
    APP_LED_STATE_ON_CHARGING,
    APP_LED_STATE_OFF_CHARGING,
    APP_LED_STATE_CHARGE_DONE,
    APP_LED_STATE_OFF,
} app_led_state_t;

static app_led_state_t app_led_state_resolve(void);
static uint8_t app_led_mode_get_from_state(app_led_state_t led_state, uint32_t now);
static uint8_t app_led_mode_get_normal(uint8_t battery_percent);
static uint8_t app_led_mode_get_on_charging(uint8_t battery_percent);
static uint16_t app_led_breath_duty_get(uint32_t elapsed_ms);

static uint8_t app_latest_usb_in_status = 0;
static uint8_t app_latest_charging_status = 0;
static uint8_t app_latest_battery_percent = 0;
static app_led_state_t app_current_led_state = APP_LED_STATE_NORMAL;
static uint32_t app_led_state_enter_tick = 0;
static uint8_t app_led_factory_test_active = 0;
static uint32_t app_led_factory_test_start_tick = 0;
static uint8_t app_power_notice_led_mode = RG_LED_MODE_OFF;
static uint32_t app_power_notice_start_tick = 0;
/**
 * 程序入口
 * 完成外设初始化、寄存器初始化和任务调度
 */
int main(void)
{
    // 设置应用程序中断向量表到 App 区起始地址。
    SCB->VTOR = APP_START_ADDRESS;
    // 从 Boot 跳转进入时需要重新打开全局中断。
    __enable_irq();
    // 初始化 HAL 和系统基础时钟。
    py32_driver_init();
    // 启动独立看门狗，后续主循环正常返回时喂狗，任务卡死时触发复位。
    watchdog_driver_init();
    // 初始化 USB_IN、充电检测和 PA2 主控使能相关引脚。
    status_io_driver_init();
    // 初始化 4 路电源控制引脚，上电默认低电平不使能，后续由 IIC 控制。
    power_driver_init();
    // 初始化红绿双色指示灯输出，上电默认低电平熄灭，后续由 IIC 控制。
    rg_led_driver_init();
    // 初始化 A/B/C 按键输入引脚。
    key_driver_init();
    // 初始化 KEY_SW 驱动。
    key_sw_driver_init();
    // 初始化光敏和电池采样 ADC 外设。
    status_detect_driver_init();
    // 初始化设备寄存器表默认值。
    register_table_init();
    // 初始化 I2C 从机通信驱动。
    i2c_driver_init();
    // 注册 I2C 指令处理器。
    command_manager_init();
    // 初始化任务调度器，并绑定毫秒时间基准。
    task_manager_init(app_timestamp_ms_getter);
    // 注册按键扫描任务，以 1ms 周期刷新按键状态和内部事件。
    task_manager_add(app_key_register_update_task, 1, true, true);
    // 注册光敏分散采样任务，以 1ms 周期覆盖市电纹波相位。
    task_manager_add(status_detect_driver_light_sample_task, 1, true, true);
    // 注册输入采样任务，以 10ms 周期刷新 USB/充电/ADC 状态寄存器。
    task_manager_add(app_input_register_update_task, 10, true, false);
    // 注册输出执行任务，周期同步输出控制位到硬件。
    task_manager_add(app_output_register_apply_task, 10, true, false);
    // 注册 Boot 进入检查任务，收到 0x99 后尽快切入 Boot。
    task_manager_add(command_manager_boot_task, 1, true, false);

    // // 初始化完成后关闭 SYSCFG 时钟，降低空闲功耗。
    // __HAL_RCC_SYSCFG_CLK_DISABLE();

    while (1) {
        // 执行一轮任务调度。
        task_manager_exec();
        // 只有调度循环正常返回才喂狗，保证任务卡死时能够自动复位。
        watchdog_driver_feed();
    }
}

/**
 * 获取任务调度器使用的毫秒时间戳
 * @return 当前系统运行毫秒数
 */
static uint64_t app_timestamp_ms_getter(void)
{
    return HAL_GetTick();
}

/**
 * 扫描按键状态并刷新对外状态位
 */
static void app_key_register_update_task(void)
{
    // 扫描 A/B/C 按键原始电平并更新消抖状态与事件缓存。
    key_driver_scan_task();
    // 扫描 KEY_SW 状态并执行消抖、短按复位、300ms 开机和 1.5 秒关机逻辑。
    key_sw_driver_task();

    uint32_t now = HAL_GetTick();
    uint8_t key_sw_event = key_sw_driver_get_key_event();
    uint8_t key_flag = key_driver_get_key_flag();
    uint8_t esp32_enable;

    if (key_sw_event != KEY_SW_EVENT_NONE) {
        if (key_sw_event == KEY_SW_EVENT_RESET) {
            register_table_latch_power_reset();
        } else if (key_sw_event == KEY_SW_EVENT_POWER_ON) {
            app_power_notice_led_mode = RG_LED_MODE_GREEN;
            app_power_notice_start_tick = now;
        } else if (key_sw_event == KEY_SW_EVENT_POWER_OFF) {
            app_power_notice_led_mode = RG_LED_MODE_RED;
            app_power_notice_start_tick = now;
        }

        key_sw_driver_clear_key_event();
    }

    if (key_sw_driver_get_key_state()) {
        key_flag |= KEY_SW_FLAG;
    }

    esp32_enable = key_sw_driver_get_esp32_enable_state();
    register_table_update_power_status(key_sw_driver_get_power_on_confirmed_state());
    if (app_power_notice_led_mode == RG_LED_MODE_RED) {
        esp32_enable = 1;
    }

    // 根据 KEY_SW 独立驱动维护后的锁存状态更新 PA2 主控使能输出。
    status_io_driver_set_esp32_enable(esp32_enable);

    register_table_update_key_status(key_flag);
}

/**
 * 采集非按键输入硬件状态并刷新寄存器
 */
static void app_input_register_update_task(void)
{
    uint8_t usb_in_status = status_io_driver_get_usb_in_status();
    uint8_t charging_status = status_io_driver_get_charging_status(usb_in_status);
    uint16_t light_value = status_detect_driver_get_light_value();
    uint8_t battery_percent = 0;
    uint8_t esp32_enable;

    status_detect_driver_get_battery_level(charging_status, NULL, &battery_percent);

    register_table_update_charge_status(usb_in_status, charging_status);
    register_table_update_sensor_status(light_value, battery_percent);

    esp32_enable = key_sw_driver_get_esp32_enable_state();
    if ((battery_percent == 0U) && (!charging_status) && esp32_enable) {
        app_power_notice_led_mode = RG_LED_MODE_OFF;
        key_sw_driver_force_power_off();
        status_io_driver_set_esp32_enable(0);
        register_table_update_power_status(0);
        key_sw_driver_clear_key_event();
    }

    app_latest_usb_in_status = usb_in_status;
    app_latest_charging_status = charging_status;
    app_latest_battery_percent = battery_percent;
}

/**
 * 应用输出状态：
 * 电机输出使用主控写入的寄存器控制位，LED 输出由本地状态机接管。
 */
static void app_output_register_apply_task(void)
{
    uint8_t power_mask = register_table_get_power_mask();
    uint32_t now = HAL_GetTick();
    uint32_t led_elapsed_ms;
    uint8_t led_mode;
    uint8_t test_mode_request;
    app_led_state_t target_led_state;

    test_mode_request = register_table_take_test_mode_request();
    if (test_mode_request == 1U) {
        app_led_factory_test_active = 1;
        app_led_factory_test_start_tick = now;
    } else if (test_mode_request == 2U) {
        app_led_factory_test_active = 0;
        key_sw_driver_force_power_off();
    }

    power_driver_write_mask(power_mask);

    if (app_led_factory_test_active) {
        if ((uint32_t)(now - app_led_factory_test_start_tick) < EXTERN_MCU_LED_FACTORY_TEST_HOLD_MS) {
            led_mode = RG_LED_MODE_YELLOW;
            rg_led_driver_set(led_mode);
            return;
        }

        app_led_factory_test_active = 0;
    }

    if (app_power_notice_led_mode != RG_LED_MODE_OFF) {
        led_elapsed_ms = now - app_power_notice_start_tick;
        if ((led_elapsed_ms < EXTERN_MCU_LED_POWER_NOTICE_MS) ||
            ((app_power_notice_led_mode == RG_LED_MODE_GREEN) && (led_elapsed_ms < (EXTERN_MCU_LED_POWER_NOTICE_MS * 2U)))) {
            led_mode = (led_elapsed_ms < EXTERN_MCU_LED_POWER_NOTICE_MS) ? app_power_notice_led_mode : RG_LED_MODE_OFF;
            rg_led_driver_set(led_mode);
            return;
        }

        app_power_notice_led_mode = RG_LED_MODE_OFF;
    }

    target_led_state = app_led_state_resolve();

    if (target_led_state != app_current_led_state) {
        app_current_led_state = target_led_state;
        app_led_state_enter_tick = now;
    }

    led_elapsed_ms = now - app_led_state_enter_tick;
    led_mode = app_led_mode_get_from_state(app_current_led_state, now);

    if (app_current_led_state == APP_LED_STATE_OFF_CHARGING) {
        rg_led_driver_set_red_breath(app_led_breath_duty_get(led_elapsed_ms));
    } else {
        rg_led_driver_set(led_mode);
    }

}

static app_led_state_t app_led_state_resolve(void)
{
    uint8_t esp32_enable = key_sw_driver_get_esp32_enable_state();
    uint8_t power_on_confirmed = key_sw_driver_get_power_on_confirmed_state();

    /*
     * LED 状态优先级：
     * 1. USB 插入且电量达到充满阈值时，优先显示充满绿灯；
     * 2. USB 插入时按 ESP32 供电保持状态区分开机充电/关机充电；
     * 3. 非 USB 场景下，300ms 开机确认前和关机后都保持灭灯；
     * 4. 非 USB 且已确认开机后，才进入普通电量显示和普通低电闪烁。
     */
    if (app_latest_usb_in_status) {
        if ((!app_latest_charging_status) || (app_latest_battery_percent >= EXTERN_MCU_LED_BATTERY_FULL_PERCENT)) {
            return APP_LED_STATE_CHARGE_DONE;
        }

        if (esp32_enable) {
            return APP_LED_STATE_ON_CHARGING;
        }

        return APP_LED_STATE_OFF_CHARGING;
    }

    if ((!esp32_enable) || (!power_on_confirmed)) {
        return APP_LED_STATE_OFF;
    }

    if (app_latest_battery_percent < EXTERN_MCU_LED_BATTERY_LOW_PERCENT) {
        return APP_LED_STATE_NORMAL_LOW;
    }

    return APP_LED_STATE_NORMAL;
}

static uint8_t app_led_mode_get_normal(uint8_t battery_percent)
{
    if (battery_percent >= EXTERN_MCU_LED_BATTERY_GREEN_PERCENT) {
        return RG_LED_MODE_GREEN;
    }

    return RG_LED_MODE_YELLOW;
}

static uint8_t app_led_mode_get_on_charging(uint8_t battery_percent)
{
    /*
     * 开机充电的低电阈值按需求独立为 20%：
     * >=50% 绿灯，20%~49% 黄灯，0%~19% 红灯。
     */
    if (battery_percent >= EXTERN_MCU_LED_BATTERY_GREEN_PERCENT) {
        return RG_LED_MODE_GREEN;
    }

    if (battery_percent >= EXTERN_MCU_LED_ON_CHARGE_RED_PERCENT) {
        return RG_LED_MODE_YELLOW;
    }

    return RG_LED_MODE_RED;
}

static uint16_t app_led_breath_duty_get(uint32_t elapsed_ms)
{
    uint32_t cycle_ms = EXTERN_MCU_LED_CHARGE_BREATH_CYCLE_MS;
    uint32_t half_cycle_ms = cycle_ms / 2U;
    uint32_t phase_ms = elapsed_ms % cycle_ms;
    uint32_t ramp_ms;
    uint32_t linear_duty;
    uint32_t duty_value;

    if (half_cycle_ms == 0U) {
        return RG_LED_PWM_DUTY_MAX;
    }

    ramp_ms = (phase_ms < half_cycle_ms) ? phase_ms : (cycle_ms - phase_ms);
    linear_duty = (ramp_ms * RG_LED_PWM_DUTY_MAX) / half_cycle_ms;
    duty_value = (linear_duty * linear_duty * ((3U * RG_LED_PWM_DUTY_MAX) - (2U * linear_duty))) /
                 (RG_LED_PWM_DUTY_MAX * RG_LED_PWM_DUTY_MAX);

    if (duty_value <= EXTERN_MCU_LED_CHARGE_BREATH_EDGE_DEADBAND) {
        return 0U;
    }

    if (duty_value >= (RG_LED_PWM_DUTY_MAX - EXTERN_MCU_LED_CHARGE_BREATH_EDGE_DEADBAND)) {
        return RG_LED_PWM_DUTY_MAX;
    }

    return (uint16_t)duty_value;
}

static uint8_t app_led_mode_get_from_state(app_led_state_t led_state, uint32_t now)
{
    uint32_t elapsed_ms = now - app_led_state_enter_tick;
    uint32_t cycle_ms;
    uint32_t phase_ms;

    switch (led_state) {
    case APP_LED_STATE_OFF:
        return RG_LED_MODE_OFF;

    case APP_LED_STATE_CHARGE_DONE:
        return RG_LED_MODE_GREEN;

    case APP_LED_STATE_OFF_CHARGING:
        return RG_LED_MODE_RED_BREATH;

    case APP_LED_STATE_ON_CHARGING:
        /*
         * 开机充电用“当前电量颜色亮 5 秒、灭 1 秒”的呼吸式提示。
         * 低电时也只按红灯常亮参与该周期，不再叠加 2Hz 低电闪烁。
         */
        cycle_ms = EXTERN_MCU_LED_ON_CHARGE_SHOW_MS + EXTERN_MCU_LED_ON_CHARGE_OFF_MS;
        phase_ms = elapsed_ms % cycle_ms;
        if (phase_ms >= EXTERN_MCU_LED_ON_CHARGE_SHOW_MS) {
            return RG_LED_MODE_OFF;
        }
        return app_led_mode_get_on_charging(app_latest_battery_percent);

    case APP_LED_STATE_NORMAL_LOW:
        /*
         * 普通非充电低电状态单独处理为 2Hz 红灯闪烁，
         * 和开机充电低电的 5s/1s 提示区分开。
         */
        return ((elapsed_ms / EXTERN_MCU_LED_LOW_BLINK_HALF_MS) & 0x01U) ? RG_LED_MODE_OFF : RG_LED_MODE_RED;

    case APP_LED_STATE_NORMAL:
    default:
        return app_led_mode_get_normal(app_latest_battery_percent);
    }
}
