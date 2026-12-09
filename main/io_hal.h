#ifndef IO_HAL_H
#define IO_HAL_H

#include "esp_err.h"

esp_err_t io_hal_init(void);
char keypad_get_key(void);
esp_err_t rgb_blue(void);
esp_err_t rgb_green(void);
esp_err_t rgb_red(void);
esp_err_t rgb_off(void);

#endif
