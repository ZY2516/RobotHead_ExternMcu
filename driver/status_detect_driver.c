#include "status_detect_driver.h"
#include "Constant.h"

#define STATUS_ADC_BATTERY_SAMPLE_COUNT       8  // 电池 ADC 采样次数，保持原有电量规则
#define STATUS_ADC_LIGHT_STARTUP_SAMPLE_COUNT 16 // 光敏启动初值采样次数
#define STATUS_ADC_LIGHT_FRAME_SAMPLE_COUNT   20 // 光敏按 1ms 分散采样，20 点覆盖 20ms 市电周期
#define STATUS_ADC_DISABLE_TIMEOUT_MS         10U
#define STATUS_LIGHT_AVG_WINDOW_COUNT         8  // 光敏跨帧滑动平均窗口，20ms 帧周期下约 160ms

/* 根据官方 ADC 例程，PY32F002 上 PA6 对应 ADC 通道 3，PA7 对应 ADC 通道 4。 */
#define STATUS_ADC_CHANNEL_BATTERY ADC_CHANNEL_3
#define STATUS_ADC_CHANNEL_LIGHT   ADC_CHANNEL_4

static ADC_HandleTypeDef AdcHandle;
static uint8_t battery_level_initialized = 0;
static uint8_t battery_stable_percent = 0;
static uint32_t battery_filtered_raw_scaled = 0;
static int8_t battery_percent_candidate_direction = 0;
static uint32_t battery_percent_candidate_tick = 0;
static uint8_t battery_startup_avg_done = 0;
static uint32_t battery_startup_avg_start_tick = 0;
static uint32_t battery_startup_raw_total = 0;
static uint16_t battery_startup_raw_count = 0;
static uint8_t light_value_initialized = 0;
static uint8_t light_value_index = 0;
static uint16_t light_value_buffer[STATUS_LIGHT_AVG_WINDOW_COUNT];
static uint32_t light_value_total = 0;
static uint16_t light_filtered_value = 0;
static uint8_t light_frame_sample_count = 0;
static uint32_t light_frame_total = 0;
static uint16_t light_frame_min_value = 0xFFFFU;
static uint16_t light_frame_max_value = 0;

/**
 * 将电池 ADC 原始值按配置阈值换算为 0~100 百分比。
 */
static uint8_t status_detect_driver_get_battery_percent_from_raw(uint16_t raw_value);


/**
 * 将 ADC 切换到指定通道
 * 该系列芯片的通道选择寄存器需要在 ADC 停止/关闭后再改写，
 * 且每次只保留一个通道，避免多个通道同时挂在 sequencer 上导致读值串扰。
 * @param channel ADC 通道号
 */
static void status_detect_driver_select_channel(uint32_t channel)
{
    uint32_t start_tick = HAL_GetTick();

    (void)HAL_ADC_Stop(&AdcHandle);

    if (ADC_IS_ENABLE(&AdcHandle) != RESET) {
        __HAL_ADC_DISABLE(&AdcHandle);

        while (ADC_IS_ENABLE(&AdcHandle) != RESET) {
            if ((HAL_GetTick() - start_tick) > STATUS_ADC_DISABLE_TIMEOUT_MS) {
                APP_ErrorHandler(3, 3);
            }
        }
    }

    AdcHandle.Instance->CHSELR = ADC_CHSELR_CHANNEL(channel);
}

static void status_detect_driver_light_frame_reset(void)
{
    light_frame_sample_count = 0;
    light_frame_total = 0;
    light_frame_min_value = 0xFFFFU;
    light_frame_max_value = 0;
}

static void status_detect_driver_light_filter_push(uint16_t frame_value)
{
    if (!light_value_initialized) {
        for (uint8_t i = 0; i < STATUS_LIGHT_AVG_WINDOW_COUNT; i++) {
            light_value_buffer[i] = frame_value;
            light_value_total += frame_value;
        }
        light_value_initialized = 1;
        light_value_index = 0;
    } else {
        light_value_total -= light_value_buffer[light_value_index];
        light_value_buffer[light_value_index] = frame_value;
        light_value_total += frame_value;

        light_value_index++;
        if (light_value_index >= STATUS_LIGHT_AVG_WINDOW_COUNT) {
            light_value_index = 0;
        }
    }

    light_filtered_value = (uint16_t)((light_value_total + (STATUS_LIGHT_AVG_WINDOW_COUNT / 2U)) /
                                     STATUS_LIGHT_AVG_WINDOW_COUNT);
}

/**
 * 读取指定 ADC 通道并做多次平均
 * @param channel ADC 通道号
 * @return 平均后的原始 ADC 值
 */
static uint16_t status_detect_driver_read_adc(uint32_t channel, uint8_t sample_count, uint8_t remove_extreme)
{
    uint32_t adc_total_value = 0;
    uint16_t adc_min_value = 0xFFFFU;
    uint16_t adc_max_value = 0;
    uint16_t adc_value;

    status_detect_driver_select_channel(channel);

    for (uint8_t i = 0; i < sample_count; i++) {
        if (HAL_ADC_Start(&AdcHandle) != HAL_OK) {
            APP_ErrorHandler(3, 4);
        }

        if (HAL_ADC_PollForConversion(&AdcHandle, 10) != HAL_OK) {
            APP_ErrorHandler(3, 5);
        }

        adc_value = HAL_ADC_GetValue(&AdcHandle);
        adc_total_value += adc_value;
        if (adc_value < adc_min_value) {
            adc_min_value = adc_value;
        }
        if (adc_value > adc_max_value) {
            adc_max_value = adc_value;
        }
        HAL_ADC_Stop(&AdcHandle);
    }

    if (remove_extreme && sample_count > 2U) {
        adc_total_value -= adc_min_value;
        adc_total_value -= adc_max_value;
        sample_count -= 2U;
    }

    return (uint16_t)(adc_total_value / sample_count);
}

/**
 * 按空电/满电 ADC 阈值将原始值线性换算为百分比。
 */
static uint8_t status_detect_driver_get_battery_percent_from_raw(uint16_t raw_value)
{
    uint32_t percent;

    if (raw_value <= EXTERN_MCU_BATTERY_RAW_EMPTY) {
        return 0;
    }

    if (raw_value >= EXTERN_MCU_BATTERY_RAW_FULL) {
        return 100;
    }

    percent = ((uint32_t)(raw_value - EXTERN_MCU_BATTERY_RAW_EMPTY) * 100U) /
              (EXTERN_MCU_BATTERY_RAW_FULL - EXTERN_MCU_BATTERY_RAW_EMPTY);

    if (percent > 100U) {
        percent = 100U;
    }

    return (uint8_t)percent;
}

/**
 * 初始化光敏和电池采样 ADC 外设
 */
void status_detect_driver_init(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_ADC_CLK_ENABLE();

    GPIO_InitTypeDef GPIO_InitStruct;

    GPIO_InitStruct.Pin = GPIO_PIN_6 | GPIO_PIN_7;
    GPIO_InitStruct.Mode = GPIO_MODE_ANALOG;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    AdcHandle.Instance = ADC1;
    AdcHandle.Init.ClockPrescaler = ADC_CLOCK_SYNC_PCLK_DIV4;
    AdcHandle.Init.Resolution = ADC_RESOLUTION_12B;
    AdcHandle.Init.DataAlign = ADC_DATAALIGN_RIGHT;
    AdcHandle.Init.ScanConvMode = ADC_SCAN_DIRECTION_FORWARD;
    AdcHandle.Init.EOCSelection = ADC_EOC_SINGLE_CONV;
    AdcHandle.Init.LowPowerAutoWait = DISABLE;
    AdcHandle.Init.ContinuousConvMode = DISABLE;
    AdcHandle.Init.DiscontinuousConvMode = DISABLE;
    AdcHandle.Init.ExternalTrigConv = ADC_SOFTWARE_START;
    AdcHandle.Init.ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_NONE;
    AdcHandle.Init.Overrun = ADC_OVR_DATA_OVERWRITTEN;
    AdcHandle.Init.SamplingTimeCommon = ADC_SAMPLETIME_239CYCLES_5;

    if (HAL_ADC_Init(&AdcHandle) != HAL_OK) {
        APP_ErrorHandler(3, 1);
    }

    if (HAL_ADCEx_Calibration_Start(&AdcHandle) != HAL_OK) {
        APP_ErrorHandler(3, 2);
    }

    light_value_initialized = 0;
    light_value_index = 0;
    light_value_total = 0;
    light_filtered_value = 0;
    status_detect_driver_light_frame_reset();

    status_detect_driver_light_filter_push(status_detect_driver_read_adc(STATUS_ADC_CHANNEL_LIGHT,
                                                                         STATUS_ADC_LIGHT_STARTUP_SAMPLE_COUNT,
                                                                         1));
}

/**
 * 执行一次光敏 ADC 分散采样。
 * 该函数由 1ms 任务调用，凑满 20 个样点后再更新光敏滤波值，避免 10ms 固定采样和 100Hz 纹波形成慢拍频。
 */
void status_detect_driver_light_sample_task(void)
{
    uint16_t adc_value = status_detect_driver_read_adc(STATUS_ADC_CHANNEL_LIGHT, 1, 0);
    uint32_t frame_total;
    uint8_t frame_count;
    uint16_t frame_value;

    light_frame_total += adc_value;
    if (adc_value < light_frame_min_value) {
        light_frame_min_value = adc_value;
    }
    if (adc_value > light_frame_max_value) {
        light_frame_max_value = adc_value;
    }

    light_frame_sample_count++;
    if (light_frame_sample_count < STATUS_ADC_LIGHT_FRAME_SAMPLE_COUNT) {
        return;
    }

    frame_total = light_frame_total;
    frame_count = light_frame_sample_count;
    if (frame_count > 2U) {
        frame_total -= light_frame_min_value;
        frame_total -= light_frame_max_value;
        frame_count -= 2U;
    }

    frame_value = (uint16_t)(frame_total / frame_count);
    status_detect_driver_light_frame_reset();
    status_detect_driver_light_filter_push(frame_value);
}

/**
 * 获取光敏平均滤波 ADC 值
 * @return 光敏平均滤波值
 */
uint16_t status_detect_driver_get_light_value(void)
{
    return light_filtered_value;
}

/**
 * 获取电池检测原始 ADC 采样值
 * @return 电池检测原始值
 */
uint16_t status_detect_driver_get_battery_value(void)
{
    return status_detect_driver_read_adc(STATUS_ADC_CHANNEL_BATTERY, STATUS_ADC_BATTERY_SAMPLE_COUNT, 0);
}

/**
 * 获取电池原始 ADC 和稳定后的百分比。
 * 百分比使用 IIR 滤波后的 ADC 计算，目标持续满足保持时间后每次最多变化 1%。
 * 未处于充电中时禁止百分比回升，充电中仍允许百分比下降。
 * 上电初期先快速累计平均一段时间，避免 ADC 前几次采样偏差影响初始显示。
 */
void status_detect_driver_get_battery_level(uint8_t charging_status, uint16_t *battery_raw, uint8_t *battery_percent)
{
    uint32_t now = HAL_GetTick();
    uint16_t raw_value = status_detect_driver_get_battery_value();
    uint16_t filtered_raw_value;
    uint16_t startup_avg_raw;
    uint8_t target_percent;
    int8_t target_direction;
    uint32_t hold_ms;

    if (!battery_level_initialized) {
        battery_startup_avg_start_tick = now;
        battery_startup_raw_total = raw_value;
        battery_startup_raw_count = 1;
        battery_stable_percent = status_detect_driver_get_battery_percent_from_raw(raw_value);
        battery_filtered_raw_scaled = ((uint32_t)raw_value) << EXTERN_MCU_BATTERY_FILTER_SHIFT;
        battery_percent_candidate_direction = 0;
        battery_percent_candidate_tick = now;
        battery_startup_avg_done = 0;
        battery_level_initialized = 1;
    } else if (!battery_startup_avg_done) {
        if (battery_startup_raw_count < UINT16_MAX) {
            battery_startup_raw_total += raw_value;
            battery_startup_raw_count++;
        }

        startup_avg_raw = (uint16_t)(battery_startup_raw_total / battery_startup_raw_count);
        battery_stable_percent = status_detect_driver_get_battery_percent_from_raw(startup_avg_raw);
        battery_filtered_raw_scaled = ((uint32_t)startup_avg_raw) << EXTERN_MCU_BATTERY_FILTER_SHIFT;
        battery_percent_candidate_direction = 0;
        battery_percent_candidate_tick = now;

        if ((uint32_t)(now - battery_startup_avg_start_tick) >= EXTERN_MCU_BATTERY_STARTUP_AVG_MS) {
            battery_startup_avg_done = 1;
        }
    } else {
        battery_filtered_raw_scaled = battery_filtered_raw_scaled -
                                      (battery_filtered_raw_scaled >> EXTERN_MCU_BATTERY_FILTER_SHIFT) +
                                      raw_value;
        filtered_raw_value = (uint16_t)((battery_filtered_raw_scaled +
                                         (1UL << (EXTERN_MCU_BATTERY_FILTER_SHIFT - 1U))) >>
                                        EXTERN_MCU_BATTERY_FILTER_SHIFT);
        target_percent = status_detect_driver_get_battery_percent_from_raw(filtered_raw_value);

        if (target_percent > battery_stable_percent) {
            target_direction = charging_status ? 1 : 0;
            hold_ms = EXTERN_MCU_BATTERY_PERCENT_RISE_HOLD_MS;
        } else if (target_percent < battery_stable_percent) {
            target_direction = -1;
            hold_ms = EXTERN_MCU_BATTERY_PERCENT_FALL_HOLD_MS;
        } else {
            target_direction = 0;
            hold_ms = 0;
        }

        if (target_direction == 0) {
            battery_percent_candidate_direction = 0;
            battery_percent_candidate_tick = now;
        } else {
            /*
             * 百分比显示采用“候选持续确认”：
             * 第一次发现目标值高于/低于当前显示值时开始计时，
             * 只有方向连续保持到对应时间后才移动 1%，期间恢复则取消候选。
             */
            if (battery_percent_candidate_direction != target_direction) {
                battery_percent_candidate_direction = target_direction;
                battery_percent_candidate_tick = now;
            }

            if ((uint32_t)(now - battery_percent_candidate_tick) >= hold_ms) {
                if (target_direction > 0) {
                    battery_stable_percent++;
                } else {
                    battery_stable_percent--;
                }

                battery_percent_candidate_direction = 0;
                battery_percent_candidate_tick = now;
            }
        }
    }

    if (battery_raw != NULL) {
        *battery_raw = raw_value;
    }
    if (battery_percent != NULL) {
        *battery_percent = battery_stable_percent;
    }
}
