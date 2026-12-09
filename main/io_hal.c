#include "esp_err.h"
#include "io_hal.h"

#include <stdbool.h>

#include "driver/gpio.h"
#include "esp_timer.h"

#define ROWS 4
#define COLS 4

#define BLUE_GPIO GPIO_NUM_4
#define RED_GPIO GPIO_NUM_6
#define GREEN_GPIO GPIO_NUM_5

#define RGB_LED_COMMON_ANODE 1
#define KEYPAD_DEBOUNCE_US 30000

static const gpio_num_t row_pins[ROWS] = {
       GPIO_NUM_15, GPIO_NUM_16, GPIO_NUM_17, GPIO_NUM_18
};

static const gpio_num_t col_pins[COLS] = {
       GPIO_NUM_10, GPIO_NUM_11, GPIO_NUM_12, GPIO_NUM_13
};

static const char key_map[COLS][ROWS] = {
    {'1', '2', '3', 'A'},
    {'4', '5', '6', 'B'},
    {'7', '8', '9', 'C'},
    {'*', '0', '#', 'D'}
};

static esp_err_t set_rgb(bool red, bool green, bool blue)
{
    int on_level = RGB_LED_COMMON_ANODE ? 0 : 1;
    int off_level = !on_level;
    esp_err_t err;

    err = gpio_set_level(RED_GPIO, red ? on_level : off_level);
    if (err != ESP_OK) {
        return err;
    }

    err = gpio_set_level(GREEN_GPIO, green ? on_level : off_level);
    if (err != ESP_OK) {
        return err;
    }

    return gpio_set_level(BLUE_GPIO, blue ? on_level : off_level);
}

esp_err_t io_hal_init(void)
{
    uint64_t led_mask = (1ULL << BLUE_GPIO) |
                        (1ULL << RED_GPIO) |
                        (1ULL << GREEN_GPIO);
    uint64_t row_mask = 0;
    uint64_t col_mask = 0;

    for (int i = 0; i < ROWS; i++) {
        row_mask |= 1ULL << row_pins[i];
    }
    for (int i = 0; i < COLS; i++) {
        col_mask |= 1ULL << col_pins[i];
    }

    gpio_config_t led_config = {
        .pin_bit_mask = led_mask,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };
    esp_err_t err = gpio_config(&led_config);
    if (err != ESP_OK) {
        return err;
    }

    gpio_config_t row_config = {
        .pin_bit_mask = row_mask,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };
    err = gpio_config(&row_config);
    if (err != ESP_OK) {
        return err;
    }

    gpio_config_t col_config = {
        .pin_bit_mask = col_mask,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };
    err = gpio_config(&col_config);
    if (err != ESP_OK) {
        return err;
    }

    for (int i = 0; i < ROWS; i++) {
        err = gpio_set_level(row_pins[i], 1);
        if (err != ESP_OK) {
            return err;
        }
    }

    return rgb_off();
}

static char scan_keypad(void)
{
    for (int row = 0; row < ROWS; row++) {
        ESP_ERROR_CHECK(gpio_set_level(row_pins[row], 0));

        for (int col = 0; col < COLS; col++) {
            if (gpio_get_level(col_pins[col]) == 0) {
                char key = key_map[row][col];
                ESP_ERROR_CHECK(gpio_set_level(row_pins[row], 1));
                return key;
            }
        }

        ESP_ERROR_CHECK(gpio_set_level(row_pins[row], 1));
    }

    return '\0';
}

char keypad_get_key(void)
{
    static char candidate_key;
    static char stable_key;
    static int64_t candidate_since_us;

    char raw_key = scan_keypad();
    int64_t now_us = esp_timer_get_time();

    if (raw_key != candidate_key) {
        candidate_key = raw_key;
        candidate_since_us = now_us;
        return '\0';
    }

    if (raw_key != stable_key &&
        now_us - candidate_since_us >= KEYPAD_DEBOUNCE_US) {
        stable_key = raw_key;
        return stable_key;
    }

    return '\0';
}

esp_err_t rgb_blue(void)
{
    return set_rgb(false, false, true);
}

esp_err_t rgb_green(void)
{
    return set_rgb(false, true, false);
}

esp_err_t rgb_red(void)
{
    return set_rgb(true, false, false);
}

esp_err_t rgb_off(void)
{
    return set_rgb(false, false, false);
}
