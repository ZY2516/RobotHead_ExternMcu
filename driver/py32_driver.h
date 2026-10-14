#ifndef __PY32_DRIVER_H__
#define __PY32_DRIVER_H__

#include "py32f0xx_hal.h"

void py32_driver_init(void);
void APP_ErrorHandler(int error_type, int error_code);
void APP_WarnHandler(int error_type, int error_code);


#endif