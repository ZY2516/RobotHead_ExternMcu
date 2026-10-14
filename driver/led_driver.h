#ifndef __BTN_DRIVER_H__
#define __BTN_DRIVER_H__

#include <stdint.h>

void led_driver_init();
void led_driver_control(uint8_t state);

#endif