#ifndef __RGB_LED_DRIVER_H__
#define __RGB_LED_DRIVER_H__

#include "py32_driver.h"

#define RGB_LED_COUNT        2U
#define RGB_LED_INDEX_FIRST  0U
#define RGB_LED_INDEX_SECOND 1U

typedef struct {
    uint8_t red;
    uint8_t green;
    uint8_t blue;
} rgb_led_color_t;

/**
 * RGB 灯驱动初始化
 * PA0 连接两颗串联的 WS2812B，初始化后两颗灯均保持熄灭。
 */
void rgb_led_driver_init(void);

/**
 * 关闭两颗 RGB 灯并释放输出引脚
 */
void rgb_led_driver_deinit(void);

/**
 * 设置指定 RGB 灯颜色
 * 两颗灯分别保存颜色，修改其中一颗不会覆盖另一颗的颜色。
 * @param led_index 灯序号，取值参考 RGB_LED_INDEX_* 定义
 * @param red 红色亮度，范围 0~255
 * @param green 绿色亮度，范围 0~255
 * @param blue 蓝色亮度，范围 0~255
 */
void rgb_led_driver_set_color(uint8_t led_index, uint8_t red, uint8_t green, uint8_t blue);

/**
 * 将两颗 RGB 灯设置为相同颜色
 * 当前电源和充电状态指示逻辑通过该接口同步显示两颗灯。
 * @param red 红色亮度，范围 0~255
 * @param green 绿色亮度，范围 0~255
 * @param blue 蓝色亮度，范围 0~255
 */
void rgb_led_driver_set_all_color(uint8_t red, uint8_t green, uint8_t blue);

/**
 * 获取指定 RGB 灯的颜色缓存
 * @param led_index 灯序号，取值参考 RGB_LED_INDEX_* 定义
 * @param color 颜色输出指针
 * @return 参数有效时返回 1，否则返回 0
 */
uint8_t rgb_led_driver_get_color(uint8_t led_index, rgb_led_color_t *color);

#endif
