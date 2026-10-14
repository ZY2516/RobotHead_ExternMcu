#include "watchdog_driver.h"

#define WATCHDOG_INIT_ERROR_TYPE     7
#define WATCHDOG_LSI_ERROR_CODE      1
#define WATCHDOG_INIT_ERROR_CODE     2
#define WATCHDOG_REFRESH_ERROR_CODE  3

#if EXTERN_MCU_WATCHDOG_ENABLE
static IWDG_HandleTypeDef watchdog_handle;
#endif

void watchdog_driver_init(void)
{
#if EXTERN_MCU_WATCHDOG_ENABLE
    RCC_OscInitTypeDef osc_init = {0};

    /*
     * IWDG 使用独立 LSI 时钟。App 的系统时钟初始化会关闭 LSI，
     * 所以这里在启动 IWDG 前单独打开，避免依赖外部初始化顺序。
     */
    osc_init.OscillatorType = RCC_OSCILLATORTYPE_LSI;
    osc_init.LSIState = RCC_LSI_ON;
    osc_init.LSICalibrationValue = RCC_LSICALIBRATION_32768Hz;
    if (HAL_RCC_OscConfig(&osc_init) != HAL_OK) {
        APP_ErrorHandler(WATCHDOG_INIT_ERROR_TYPE, WATCHDOG_LSI_ERROR_CODE);
    }

    watchdog_handle.Instance = IWDG;
    watchdog_handle.Init.Prescaler = IWDG_PRESCALER_32;
    watchdog_handle.Init.Reload = EXTERN_MCU_WATCHDOG_RELOAD_VALUE;

    if (HAL_IWDG_Init(&watchdog_handle) != HAL_OK) {
        APP_ErrorHandler(WATCHDOG_INIT_ERROR_TYPE, WATCHDOG_INIT_ERROR_CODE);
    }
#endif
}

void watchdog_driver_feed(void)
{
#if EXTERN_MCU_WATCHDOG_ENABLE
    if (HAL_IWDG_Refresh(&watchdog_handle) != HAL_OK) {
        APP_ErrorHandler(WATCHDOG_INIT_ERROR_TYPE, WATCHDOG_REFRESH_ERROR_CODE);
    }
#endif
}
