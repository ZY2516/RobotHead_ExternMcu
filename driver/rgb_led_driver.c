#include "Constant.h"

// 新硬件暂不使用 RGB，保留驱动代码但不参与编译。
#if EXTERN_MCU_RGB_LED_ENABLED
#include "rgb_led_driver.h"

/* 系统主频为 24MHz，以下 NOP 数量按 WS2812B 单线时序标定。 */
#define RGB_LED_RESET_DELAY_LOOP 500U

static rgb_led_color_t rgb_led_color_cache[RGB_LED_COUNT];

static void rgb_led_driver_send_bit(uint8_t bit_value);
static void rgb_led_driver_send_byte(uint8_t value);
static void rgb_led_driver_refresh(void);

/**
 * 发送一个 WS2812B 数据位
 * @param bit_value 0 发送逻辑 0，非 0 发送逻辑 1
 */
static void rgb_led_driver_send_bit(uint8_t bit_value)
{
    if (bit_value) {
        GPIOA->BSRR = GPIO_BSRR_BS0;
        __NOP(); __NOP(); __NOP(); __NOP(); __NOP();
        __NOP(); __NOP(); __NOP(); __NOP(); __NOP();
        __NOP(); __NOP(); __NOP(); __NOP(); __NOP();
        GPIOA->BSRR = GPIO_BSRR_BR0;
        __NOP(); __NOP(); __NOP(); __NOP(); __NOP();
    } else {
        GPIOA->BSRR = GPIO_BSRR_BS0;
        __NOP(); __NOP(); __NOP(); __NOP(); __NOP(); __NOP();
        GPIOA->BSRR = GPIO_BSRR_BR0;
        __NOP(); __NOP(); __NOP(); __NOP(); __NOP();
        __NOP(); __NOP(); __NOP(); __NOP(); __NOP();
        __NOP(); __NOP(); __NOP(); __NOP();
    }
}

/**
 * 从高位到低位发送一个字节
 * @param value 待发送数据
 */
static void rgb_led_driver_send_byte(uint8_t value)
{
    uint8_t mask;

    for (mask = 0x80U; mask != 0U; mask >>= 1U) {
        rgb_led_driver_send_bit((value & mask) != 0U);
    }
}

/**
 * 按灯链顺序发送两颗灯的颜色缓存
 * WS2812B 的单颗数据顺序为 GRB。发送期间关闭中断，避免位时序被打断；
 * 发送完成后恢复调用前的中断状态，并保持低电平完成数据锁存。
 */
static void rgb_led_driver_refresh(void)
{
    uint32_t primask = __get_PRIMASK();
    uint8_t led_index;
    volatile uint16_t reset_delay;

    __disable_irq();
    for (led_index = 0; led_index < RGB_LED_COUNT; led_index++) {
        rgb_led_driver_send_byte(rgb_led_color_cache[led_index].green);
        rgb_led_driver_send_byte(rgb_led_color_cache[led_index].red);
        rgb_led_driver_send_byte(rgb_led_color_cache[led_index].blue);
    }
    GPIOA->BSRR = GPIO_BSRR_BR0;
    if (primask == 0U) {
        __enable_irq();
    }

    // WS2812B 需要保持低电平超过 50us 才会锁存本帧颜色。
    for (reset_delay = 0; reset_delay < RGB_LED_RESET_DELAY_LOOP; reset_delay++) {
        __NOP();
    }
}

/**
 * RGB 灯驱动初始化
 */
void rgb_led_driver_init(void)
{
    GPIO_InitTypeDef GPIO_InitStruct;
    uint8_t led_index;

    __HAL_RCC_GPIOA_CLK_ENABLE();

    // 先写低电平再切换为输出，避免初始化阶段产生无效灯光数据。
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0, GPIO_PIN_RESET);
    GPIO_InitStruct.Pin = GPIO_PIN_0;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    for (led_index = 0; led_index < RGB_LED_COUNT; led_index++) {
        rgb_led_color_cache[led_index].red = 0;
        rgb_led_color_cache[led_index].green = 0;
        rgb_led_color_cache[led_index].blue = 0;
    }
    rgb_led_driver_refresh();
}

/**
 * 关闭 RGB 灯并释放输出引脚
 */
void rgb_led_driver_deinit(void)
{
    rgb_led_driver_set_all_color(0U, 0U, 0U);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0, GPIO_PIN_RESET);
    HAL_GPIO_DeInit(GPIOA, GPIO_PIN_0);
}

/**
 * 设置指定 RGB 灯颜色
 */
void rgb_led_driver_set_color(uint8_t led_index, uint8_t red, uint8_t green, uint8_t blue)
{
    if (led_index >= RGB_LED_COUNT) {
        return;
    }

    if ((rgb_led_color_cache[led_index].red == red) && (rgb_led_color_cache[led_index].green == green) && (rgb_led_color_cache[led_index].blue == blue)) {
        return;
    }

    rgb_led_color_cache[led_index].red = red;
    rgb_led_color_cache[led_index].green = green;
    rgb_led_color_cache[led_index].blue = blue;
    rgb_led_driver_refresh();
}

/**
 * 将两颗 RGB 灯设置为相同颜色
 */
void rgb_led_driver_set_all_color(uint8_t red, uint8_t green, uint8_t blue)
{
    uint8_t led_index;
    uint8_t color_changed = 0;

    for (led_index = 0; led_index < RGB_LED_COUNT; led_index++) {
        if ((rgb_led_color_cache[led_index].red != red) || (rgb_led_color_cache[led_index].green != green) || (rgb_led_color_cache[led_index].blue != blue)) {
            rgb_led_color_cache[led_index].red = red;
            rgb_led_color_cache[led_index].green = green;
            rgb_led_color_cache[led_index].blue = blue;
            color_changed = 1;
        }
    }

    if (color_changed) {
        rgb_led_driver_refresh();
    }
}

/**
 * 获取指定 RGB 灯的颜色缓存
 */
uint8_t rgb_led_driver_get_color(uint8_t led_index, rgb_led_color_t *color)
{
    if ((led_index >= RGB_LED_COUNT) || (color == NULL)) {
        return 0;
    }

    *color = rgb_led_color_cache[led_index];
    return 1;
}

#endif
