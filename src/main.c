#include "py32_driver.h"
#include "battery_driver.h"
#include "command_manager.h"
#include "Constant.h"
#include "event_io_driver.h"
#include "i2c_driver.h"
#include "key_driver.h"
#include "key_sw_driver.h"
#include "register_table.h"
#if EXTERN_MCU_RGB_LED_ENABLED
#include "rgb_led_driver.h"
#endif
#include "status_io_driver.h"
#include "swd_recovery_driver.h"
#include "task_manager.h"
#include "vibration_driver.h"
#include "watchdog_driver.h"

#if EXTERN_MCU_BOOT_ENABLED
#define APP_START_ADDRESS 0x08002000UL
#else
#define APP_START_ADDRESS FLASH_BASE
#endif

#if EXTERN_MCU_RGB_LED_ENABLED
#define APP_RGB_LED_NORMAL_BRIGHTNESS 64U
#define APP_LED_BREATH_DUTY_MAX       1000U
#endif

typedef enum {
    APP_LED_MODE_OFF = 0,
    APP_LED_MODE_RED,
    APP_LED_MODE_GREEN,
    APP_LED_MODE_YELLOW,
    APP_LED_MODE_RED_BREATH,
} app_led_mode_t;

#if EXTERN_MCU_RGB_LED_ENABLED
typedef enum {
    APP_LED_STATE_NORMAL = 0,
    APP_LED_STATE_NORMAL_LOW,
    APP_LED_STATE_ON_CHARGING,
    APP_LED_STATE_OFF_CHARGING,
    APP_LED_STATE_CHARGE_DONE,
    APP_LED_STATE_OFF,
} app_led_state_t;
#endif

/**
 * 获取当前系统毫秒时间戳
 */
static uint64_t app_timestamp_ms_getter(void);

/**
 * 扫描功能/电源按键并处理需要快速响应的事件和供电保持输出
 */
static void app_fast_input_task(void);

/**
 * 扫描 A/B/AI 按键，刷新稳定状态并转存待上报事件
 */
static void app_update_function_keys(void);

/**
 * 采集状态输入、刷新寄存器并执行振动输出，RGB 启用时同步灯效
 */
static void app_status_and_output_task(void);

/**
 * 同步马达控制，未确认开机或恢复 SWD 时停机并清除旧请求
 */
static void app_update_vibration_output(void);

/**
 * 根据当前硬件状态刷新实时输入寄存器
 */
static void app_update_input_register(uint8_t usb_in_status, uint8_t charging_status, uint16_t battery_raw, uint8_t battery_percent);

/**
 * 更新开关机提示计时，独立于 RGB 显示清除提示状态
 * @param now 当前系统 Tick
 */
static void app_update_power_notice(uint32_t now);

#if EXTERN_MCU_RGB_LED_ENABLED
/**
 * 更新 RGB 状态灯输出
 * @param now 当前系统 Tick
 */
static void app_update_led_output(uint32_t now);

static app_led_state_t app_led_state_resolve(void);
static app_led_mode_t app_led_mode_get_from_state(app_led_state_t led_state, uint32_t now);
static app_led_mode_t app_led_mode_get_normal(uint8_t battery_percent);
static app_led_mode_t app_led_mode_get_on_charging(uint8_t battery_percent);
static uint16_t app_led_breath_duty_get(uint32_t elapsed_ms);
static void app_led_mode_apply(app_led_mode_t led_mode);
static void app_led_red_breath_apply(uint16_t duty);
#endif

static uint8_t app_latest_usb_in_status = 0;
static uint8_t app_latest_charging_status = 0;
static uint8_t app_status_initialized = 0;
#if EXTERN_MCU_RGB_LED_ENABLED
static uint8_t app_latest_battery_percent = 0;
static app_led_state_t app_current_led_state = APP_LED_STATE_OFF;
static uint32_t app_led_state_enter_tick = 0;
static uint8_t app_led_factory_test_active = 0;
static uint32_t app_led_factory_test_start_tick = 0;
#endif
static app_led_mode_t app_power_notice_led_mode = APP_LED_MODE_OFF;
static uint32_t app_power_notice_start_tick = 0;

/**
 * 程序入口
 * 完成外设初始化、寄存器初始化和任务调度。
 */
int main(void)
{
    // Boot 暂未启用时中断向量表保持在 Flash 0 地址。
    SCB->VTOR = APP_START_ADDRESS;
    // 兼容后续从 Boot 跳转进入 App 的场景，初始化前重新打开全局中断。
    __enable_irq();

    // 初始化 HAL 和系统基础时钟。
    py32_driver_init();
    // 启动独立看门狗，任务调度卡死时由硬件复位。
    watchdog_driver_init();

    // 初始化 USB_IN、PWR_FULL、SW_IO 和 LCD_BL，背光上电默认关闭。
    status_io_driver_init();
    // 初始化 PB0/PB1/PA1 功能按键，PB2 继续用于触摸中断。
    key_driver_init();
    // 上电先保护 SWD，周期任务确认 A 连续按下 1 秒后才锁存恢复。
    swd_recovery_driver_init();
    // 初始化 RFID/触摸/SD 卡事件输入；PB6 通知输出由 SWD 业务复用开关控制。
    event_io_driver_init();
    // PA2 马达输出由 SWD 业务复用开关控制，关闭时保留 SWCLK。
    vibration_driver_init();
#if EXTERN_MCU_RGB_LED_ENABLED
    // 初始化 PA0 两颗串联 WS2812B，上电默认熄灭。
    rgb_led_driver_init();
#endif
    // 初始化 PWR_KEY 电源按键状态机。
    key_sw_driver_init();
    // 运行中复位恢复已开机状态时开启背光，USB 关机充电和开机确认前保持关闭。
    status_io_driver_set_backlight(key_sw_driver_get_power_on_confirmed_state());
    // 初始化 PA6 电池 ADC。
    battery_driver_init();

    // 初始化设备寄存器表默认值。
    register_table_init();
    // 初始化 PB3/PB4 I2C 从机通信。
    i2c_driver_init();
    // 注册 I2C 指令处理器。
    command_manager_init();

    // 初始化任务调度器，并绑定毫秒时间基准。
    task_manager_init(app_timestamp_ms_getter);
    // 1ms 扫描功能/电源按键，及时维护 SW_IO 和事件通知。
    task_manager_add(app_fast_input_task, 1, true, true);
    // 10ms 采集状态、刷新寄存器并同步输出。
    task_manager_add(app_status_and_output_task, 10, true, false);
#if EXTERN_MCU_BOOT_ENABLED
    // Boot 功能恢复后再注册进入检查任务。
    task_manager_add(command_manager_boot_task, 1, true, false);
#endif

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
 * 扫描功能/电源按键并处理需要快速响应的事件和供电保持输出
 */
static void app_fast_input_task(void)
{
    uint32_t now = HAL_GetTick();
    uint8_t key_event;
    uint8_t esp32_enable;

    // 功能按键独立于电源按键处理；A 键额外支持长按恢复 SWD。
    app_update_function_keys();

    // 执行消抖、短按复位、300ms 开机和 1.5 秒关机逻辑。
    key_sw_driver_task();
    key_event = key_sw_driver_get_key_event();

    if (key_event != KEY_SW_EVENT_NONE) {
        // 任意电源按键事件都通知主控重新读取寄存器。
        event_io_driver_latch(EVENT_IO_POWER_KEY_FLAG);

        if (key_event == KEY_SW_EVENT_POWER_ON) {
            app_power_notice_led_mode = APP_LED_MODE_GREEN;
            app_power_notice_start_tick = now;
            event_io_driver_latch(EVENT_IO_POWER_STATE_FLAG);
        } else if (key_event == KEY_SW_EVENT_POWER_OFF) {
            app_power_notice_led_mode = APP_LED_MODE_RED;
            app_power_notice_start_tick = now;
            event_io_driver_latch(EVENT_IO_POWER_STATE_FLAG);
        }

        key_sw_driver_clear_key_event();
    }

    // RGB 停用或处于工厂灯效测试时，也必须按时结束开关机提示。
    app_update_power_notice(now);

    esp32_enable = key_sw_driver_get_esp32_enable_state();
    // 保留原有 500ms 关机供电保持时间，不依赖 RGB 灯效任务结束。
    if (app_power_notice_led_mode == APP_LED_MODE_RED) {
        esp32_enable = 1;
    }
    status_io_driver_set_esp32_enable(esp32_enable);
    // 背光跟随逻辑开关机状态，关机时立即关闭，不等待 500ms 供电保持结束。
    status_io_driver_set_backlight(key_sw_driver_get_power_on_confirmed_state());
    // 马达同样跟随逻辑开关机状态，不能在 500ms 供电保持期间继续振动。
    app_update_vibration_output();
}

/**
 * 扫描 A/B/AI 按键，刷新稳定状态并转存待上报事件
 */
static void app_update_function_keys(void)
{
    uint8_t key_index;
    uint8_t key_event;
    uint8_t swd_was_active = swd_recovery_driver_is_active();

    key_driver_scan_task();
    // 先检查恢复入口，再转存事件，避免本轮通知输出继续占用 SWDIO。
    swd_recovery_driver_task();
    if (swd_was_active && (!swd_recovery_driver_is_active())) {
        // 上电判定未满足持续按 A 时启用业务输出，不重置事件输入和已锁存通知。
        vibration_driver_init();
        event_io_driver_notify_init();
    }
    register_table_update_key_status(key_driver_get_key_flag());

    for (key_index = 0; key_index < KEY_EVENT_INDEX_COUNT; key_index++) {
        key_event = key_driver_get_key_event(key_index);
        if ((key_event != KEY_EVENT_STATE_NONE) && register_table_latch_key_event(key_index, key_event)) {
            // 仅在寄存器成功接收后消费驱动事件，避免主控尚未读取时被覆盖。
            key_driver_clear_key_event(key_index);
        }
    }
}

/**
 * 采集状态输入、刷新寄存器并执行振动输出，RGB 启用时同步灯效
 */
static void app_status_and_output_task(void)
{
#if EXTERN_MCU_RGB_LED_ENABLED
    uint32_t now = HAL_GetTick();
#endif
    uint8_t usb_in_status = status_io_driver_get_usb_in_status();
    uint8_t charging_status = status_io_driver_get_charging_status(usb_in_status);
    uint16_t battery_raw = 0;
    uint8_t battery_percent = 0;
    uint8_t test_mode_request;

    battery_driver_get_level(charging_status, &battery_raw, &battery_percent);

    // 启动后的首个采样只建立基准，后续状态变化才通知主控。
    if (app_status_initialized) {
        if (usb_in_status != app_latest_usb_in_status) {
            event_io_driver_latch(EVENT_IO_USB_FLAG);
        }
        if (charging_status != app_latest_charging_status) {
            event_io_driver_latch(EVENT_IO_CHARGING_FLAG);
        }
    } else {
        app_status_initialized = 1;
    }

    app_latest_usb_in_status = usb_in_status;
    app_latest_charging_status = charging_status;
#if EXTERN_MCU_RGB_LED_ENABLED
    app_latest_battery_percent = battery_percent;
#endif

    // 非充电状态电量降到 0% 时强制关闭主控供电并通知主控状态变化。
    if ((battery_percent == 0U) && (!charging_status) && key_sw_driver_get_esp32_enable_state()) {
        app_power_notice_led_mode = APP_LED_MODE_OFF;
        key_sw_driver_force_power_off();
        status_io_driver_set_backlight(0);
        status_io_driver_set_esp32_enable(0);
        key_sw_driver_clear_key_event();
        event_io_driver_latch(EVENT_IO_POWER_STATE_FLAG);
    }

    test_mode_request = register_table_take_test_mode_request();
    if (test_mode_request == 1U) {
#if EXTERN_MCU_RGB_LED_ENABLED
        app_led_factory_test_active = 1;
        app_led_factory_test_start_tick = now;
#endif
        // RGB 停用时仅消费测试请求，不初始化或驱动 PA0。
    } else if (test_mode_request == 2U) {
#if EXTERN_MCU_RGB_LED_ENABLED
        app_led_factory_test_active = 0;
#endif
        app_power_notice_led_mode = APP_LED_MODE_OFF;
        key_sw_driver_force_power_off();
        status_io_driver_set_backlight(0);
        status_io_driver_set_esp32_enable(0);
        // 命令关机已立即处理，不再让快速任务重复触发按键关机的供电保持。
        key_sw_driver_clear_key_event();
        event_io_driver_latch(EVENT_IO_POWER_STATE_FLAG);
    }

    // 先处理所有关机来源，再同步输入和马达，避免关机命令后残留振动请求。
    app_update_input_register(usb_in_status, charging_status, battery_raw, battery_percent);
    app_update_vibration_output();

#if EXTERN_MCU_RGB_LED_ENABLED
    app_update_led_output(now);
#endif
}

/**
 * 同步马达控制，未确认开机或恢复 SWD 时停机并清除旧请求
 */
static void app_update_vibration_output(void)
{
    if ((!key_sw_driver_get_power_on_confirmed_state()) || swd_recovery_driver_is_active()) {
        register_table_clear_vibration_state();
        vibration_driver_set(0);
        return;
    }

    // 正式程序仅响应主控写入的马达控制位，不再运行周期测试。
    vibration_driver_set(register_table_get_vibration_state());
}

/**
 * 根据当前硬件状态刷新实时输入寄存器
 */
static void app_update_input_register(uint8_t usb_in_status, uint8_t charging_status, uint16_t battery_raw, uint8_t battery_percent)
{
    uint8_t input_status = 0;

    if (usb_in_status) {
        input_status |= REGISTER_INPUT_USB_FLAG;
    }
    if (charging_status) {
        input_status |= REGISTER_INPUT_CHARGING_FLAG;
    }
    if (key_sw_driver_get_key_state()) {
        input_status |= REGISTER_INPUT_POWER_KEY_FLAG;
    }
    if (event_io_driver_get_rfid_level()) {
        input_status |= REGISTER_INPUT_RFID_FLAG;
    }
    if (event_io_driver_get_touch_level()) {
        input_status |= REGISTER_INPUT_TOUCH_FLAG;
    }
    if (event_io_driver_get_sd_cd_level()) {
        input_status |= REGISTER_INPUT_SD_CD_FLAG;
    }
    if (key_sw_driver_get_power_on_confirmed_state()) {
        input_status |= REGISTER_INPUT_POWER_ON_FLAG;
    }

    register_table_update_input_status(input_status);
    register_table_update_battery_status(battery_raw, battery_percent);
}

/**
 * 更新开关机提示计时，独立于 RGB 显示清除提示状态
 * @param now 当前系统 Tick
 */
static void app_update_power_notice(uint32_t now)
{
    uint32_t elapsed_ms;

    if (app_power_notice_led_mode == APP_LED_MODE_OFF) {
        return;
    }

    elapsed_ms = now - app_power_notice_start_tick;
    if ((elapsed_ms < EXTERN_MCU_LED_POWER_NOTICE_MS) || ((app_power_notice_led_mode == APP_LED_MODE_GREEN) && (elapsed_ms < (EXTERN_MCU_LED_POWER_NOTICE_MS * 2U)))) {
        return;
    }

    app_power_notice_led_mode = APP_LED_MODE_OFF;
}

#if EXTERN_MCU_RGB_LED_ENABLED
/**
 * 更新 RGB 状态灯输出
 * @param now 当前系统 Tick
 */
static void app_update_led_output(uint32_t now)
{
    uint32_t led_elapsed_ms;
    app_led_mode_t led_mode;
    app_led_state_t target_led_state;

    // 工厂测试期间两颗灯同步显示黄色，超时后恢复正常状态机。
    if (app_led_factory_test_active) {
        if ((uint32_t)(now - app_led_factory_test_start_tick) < EXTERN_MCU_LED_FACTORY_TEST_HOLD_MS) {
            app_led_mode_apply(APP_LED_MODE_YELLOW);
            return;
        }
        app_led_factory_test_active = 0;
    }

    // 开关机提示优先于电量和充电状态显示。
    if (app_power_notice_led_mode != APP_LED_MODE_OFF) {
        led_elapsed_ms = now - app_power_notice_start_tick;
        led_mode = (led_elapsed_ms < EXTERN_MCU_LED_POWER_NOTICE_MS) ? app_power_notice_led_mode : APP_LED_MODE_OFF;
        app_led_mode_apply(led_mode);
        return;
    }

    target_led_state = app_led_state_resolve();
    if (target_led_state != app_current_led_state) {
        app_current_led_state = target_led_state;
        app_led_state_enter_tick = now;
    }

    led_elapsed_ms = now - app_led_state_enter_tick;
    led_mode = app_led_mode_get_from_state(app_current_led_state, now);

    if (app_current_led_state == APP_LED_STATE_OFF_CHARGING) {
        app_led_red_breath_apply(app_led_breath_duty_get(led_elapsed_ms));
    } else {
        app_led_mode_apply(led_mode);
    }
}

/**
 * 根据供电、充电和电量状态选择 RGB 显示状态
 * @return 当前应进入的 APP_LED_STATE_* 状态
 */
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

        return esp32_enable ? APP_LED_STATE_ON_CHARGING : APP_LED_STATE_OFF_CHARGING;
    }

    if ((!esp32_enable) || (!power_on_confirmed)) {
        return APP_LED_STATE_OFF;
    }

    if (app_latest_battery_percent < EXTERN_MCU_LED_BATTERY_LOW_PERCENT) {
        return APP_LED_STATE_NORMAL_LOW;
    }

    return APP_LED_STATE_NORMAL;
}

/**
 * 获取普通开机状态下的电量颜色
 * @param battery_percent 当前电量百分比
 * @return APP_LED_MODE_* 颜色
 */
static app_led_mode_t app_led_mode_get_normal(uint8_t battery_percent)
{
    if (battery_percent >= EXTERN_MCU_LED_BATTERY_GREEN_PERCENT) {
        return APP_LED_MODE_GREEN;
    }

    return APP_LED_MODE_YELLOW;
}

/**
 * 获取开机充电状态下的电量颜色
 * @param battery_percent 当前电量百分比
 * @return APP_LED_MODE_* 颜色
 */
static app_led_mode_t app_led_mode_get_on_charging(uint8_t battery_percent)
{
    // >=50% 绿灯，20%~49% 黄灯，0%~19% 红灯。
    if (battery_percent >= EXTERN_MCU_LED_BATTERY_GREEN_PERCENT) {
        return APP_LED_MODE_GREEN;
    }

    if (battery_percent >= EXTERN_MCU_LED_ON_CHARGE_RED_PERCENT) {
        return APP_LED_MODE_YELLOW;
    }

    return APP_LED_MODE_RED;
}

/**
 * 计算关机充电红灯呼吸亮度
 * 使用平滑步进曲线降低呼吸波形在两端的突变。
 * @param elapsed_ms 当前状态已经持续的毫秒数
 * @return 0~APP_LED_BREATH_DUTY_MAX 呼吸亮度
 */
static uint16_t app_led_breath_duty_get(uint32_t elapsed_ms)
{
    uint32_t cycle_ms = EXTERN_MCU_LED_CHARGE_BREATH_CYCLE_MS;
    uint32_t half_cycle_ms = cycle_ms / 2U;
    uint32_t phase_ms = elapsed_ms % cycle_ms;
    uint32_t ramp_ms;
    uint32_t linear_duty;
    uint32_t duty_value;

    if (half_cycle_ms == 0U) {
        return APP_LED_BREATH_DUTY_MAX;
    }

    ramp_ms = (phase_ms < half_cycle_ms) ? phase_ms : (cycle_ms - phase_ms);
    linear_duty = (ramp_ms * APP_LED_BREATH_DUTY_MAX) / half_cycle_ms;
    duty_value = (linear_duty * linear_duty *
                  ((3U * APP_LED_BREATH_DUTY_MAX) - (2U * linear_duty))) /
                 (APP_LED_BREATH_DUTY_MAX * APP_LED_BREATH_DUTY_MAX);

    if (duty_value <= EXTERN_MCU_LED_CHARGE_BREATH_EDGE_DEADBAND) {
        return 0U;
    }

    if (duty_value >= (APP_LED_BREATH_DUTY_MAX - EXTERN_MCU_LED_CHARGE_BREATH_EDGE_DEADBAND)) {
        return APP_LED_BREATH_DUTY_MAX;
    }

    return (uint16_t)duty_value;
}

/**
 * 根据 LED 状态机获取当前显示模式
 * @param led_state 当前状态机状态
 * @param now 当前系统 Tick
 * @return APP_LED_MODE_* 显示模式
 */
static app_led_mode_t app_led_mode_get_from_state(app_led_state_t led_state, uint32_t now)
{
    uint32_t elapsed_ms = now - app_led_state_enter_tick;
    uint32_t cycle_ms;
    uint32_t phase_ms;

    switch (led_state) {
    case APP_LED_STATE_OFF:
        return APP_LED_MODE_OFF;

    case APP_LED_STATE_CHARGE_DONE:
        return APP_LED_MODE_GREEN;

    case APP_LED_STATE_OFF_CHARGING:
        return APP_LED_MODE_RED_BREATH;

    case APP_LED_STATE_ON_CHARGING:
        // 开机充电按“当前电量颜色亮 5 秒、灭 1 秒”循环提示。
        cycle_ms = EXTERN_MCU_LED_ON_CHARGE_SHOW_MS + EXTERN_MCU_LED_ON_CHARGE_OFF_MS;
        phase_ms = elapsed_ms % cycle_ms;
        if (phase_ms >= EXTERN_MCU_LED_ON_CHARGE_SHOW_MS) {
            return APP_LED_MODE_OFF;
        }
        return app_led_mode_get_on_charging(app_latest_battery_percent);

    case APP_LED_STATE_NORMAL_LOW:
        // 普通非充电低电状态单独处理为 2Hz 红灯闪烁。
        return ((elapsed_ms / EXTERN_MCU_LED_LOW_BLINK_HALF_MS) & 0x01U) ? APP_LED_MODE_OFF : APP_LED_MODE_RED;

    case APP_LED_STATE_NORMAL:
    default:
        return app_led_mode_get_normal(app_latest_battery_percent);
    }
}

/**
 * 将应用显示模式转换为两颗 WS2812B 的 RGB 颜色
 * 当前产品状态提示要求两颗灯同步显示；驱动层仍保留单灯独立控制接口。
 * @param led_mode APP_LED_MODE_* 显示模式
 */
static void app_led_mode_apply(app_led_mode_t led_mode)
{
    uint8_t red = 0;
    uint8_t green = 0;

    switch (led_mode) {
    case APP_LED_MODE_RED:
        red = APP_RGB_LED_NORMAL_BRIGHTNESS;
        break;

    case APP_LED_MODE_GREEN:
        green = APP_RGB_LED_NORMAL_BRIGHTNESS;
        break;

    case APP_LED_MODE_YELLOW:
        red = APP_RGB_LED_NORMAL_BRIGHTNESS;
        green = APP_RGB_LED_NORMAL_BRIGHTNESS;
        break;

    case APP_LED_MODE_OFF:
    case APP_LED_MODE_RED_BREATH:
    default:
        break;
    }

    rgb_led_driver_set_all_color(red, green, 0U);
}

/**
 * 设置两颗 WS2812B 的红色呼吸亮度
 * @param duty 0~APP_LED_BREATH_DUTY_MAX 呼吸亮度
 */
static void app_led_red_breath_apply(uint16_t duty)
{
    uint8_t red;

    if (duty > APP_LED_BREATH_DUTY_MAX) {
        duty = APP_LED_BREATH_DUTY_MAX;
    }

    red = (uint8_t)(((uint32_t)duty * APP_RGB_LED_NORMAL_BRIGHTNESS) / APP_LED_BREATH_DUTY_MAX);
    rgb_led_driver_set_all_color(red, 0U, 0U);
}
#endif
