#include "py32_driver.h"

/**
 * 错误处理入口
 * 进入死循环停止正常任务；看门狗已启动时由看门狗复位。
 * @param error_type 错误类型
 * @param error_code 错误编号
 */
void APP_ErrorHandler(int error_type, int error_code)
{
    while (1) {
        APP_WarnHandler(error_type, error_code);
    }
}

/**
 * 保留警告处理接口，当前板无独立错误指示灯，不执行闪灯报码。
 * @param error_type 错误类型
 * @param error_code 错误编号
 */
void APP_WarnHandler(int error_type, int error_code)
{
    // PC1 已改为 USB_IN 输入，禁止再将其配置为旧板错误指示灯输出。
    (void)error_type;
    (void)error_code;
}

/**
 * 配置系统时钟为 HSI 24MHz
 */
static void APP_SystemClockConfig(void)
{
    RCC_OscInitTypeDef RCC_OscInitStruct = {0};
    RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

    /* Oscillator configuration */
    /* LSI 由独立看门狗驱动管理；App 可能由已启动 IWDG 的 Boot 跳入，这里不能尝试关闭 LSI。 */
    RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE | RCC_OSCILLATORTYPE_HSI | RCC_OSCILLATORTYPE_LSE; /* Select oscillator HSE, HSI, LSE */
    RCC_OscInitStruct.HSIState = RCC_HSI_ON;                                                                                              /* Enable HSI */
    RCC_OscInitStruct.HSIDiv = RCC_HSI_DIV1;                                                                                              /* HSI 1 frequency division */
    RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_24MHz;                                                                     /* Configure HSI clock 24MHz */
    RCC_OscInitStruct.HSEState = RCC_HSE_BYPASS_DISABLE;                                                                                  /* Close HSE bypass */
    RCC_OscInitStruct.LSEState = RCC_LSE_OFF; /* Close LSE */
    /*RCC_OscInitStruct.LSEDriver = RCC_LSEDRIVE_MEDIUM;*/
    /* Configure oscillator */
    if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK) {
        APP_ErrorHandler(1, 1);
    }

    /* Clock source configuration */
    RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_PCLK1; /* Choose to configure clock HCLK, SYSCLK, PCLK1 */
    RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_HSISYS;                                      /* Select HSISYS as the system clock */
    RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;                                             /* AHB clock 1 division */
    RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;                                              /* APB clock 1 division */
    /* Configure clock source */
    if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_0) != HAL_OK) {
        APP_ErrorHandler(1, 2);
    }
}

/**
 * HAL 底层 MSP 初始化
 */
void HAL_MspInit(void)
{
    __HAL_RCC_SYSCFG_CLK_ENABLE();
    __HAL_RCC_PWR_CLK_ENABLE();
}

/**
 * 初始化 HAL 和系统时钟
 */
void py32_driver_init(void)
{
    HAL_Init();
    APP_SystemClockConfig();
}
