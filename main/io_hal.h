#ifndef IO_HAL_H
#define IO_HAL_H

#include "esp_err.h"

// Initialize keypad and RGB GPIO pins and return the result.
esp_err_t io_hal_init(void);

// Scan for one debounced keypad press. Returns '\0' when no stable key is detected.
char keypad_get_key(void);

// Set one RGB status color or turn the common-anode RGB LED off.
esp_err_t rgb_blue(void);
esp_err_t rgb_green(void);
esp_err_t rgb_red(void);
esp_err_t rgb_off(void);

#endif
