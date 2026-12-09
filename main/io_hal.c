// -----------------------------------------------------------------------------
// GPIO hardware abstraction
// -----------------------------------------------------------------------------
// This file contains direct ESP32 GPIO operations for the 4x4 keypad and RGB
// LED. It keeps hardware pin details out of main.c.
#include "esp_err.h"
#include "io_hal.h"

#include <stdbool.h>

#include "driver/gpio.h"
#include "esp_timer.h"

// The keypad is arranged as four rows and four columns.
#define ROWS 4
#define COLS 4

// RGB LED channel pins.
#define BLUE_GPIO GPIO_NUM_4
#define RED_GPIO GPIO_NUM_6
#define GREEN_GPIO GPIO_NUM_5

// A common-anode LED turns a channel on with a logic low and off with logic high.
#define RGB_LED_COMMON_ANODE 1

// A raw keypad reading must remain unchanged for this many microseconds before
// it is accepted. This removes most electrical noise from mechanical switches.
#define KEYPAD_DEBOUNCE_US 30000

// Row pins are driven by the ESP32. They are activated one at a time during scans.
static const gpio_num_t row_pins[ROWS] = {
       GPIO_NUM_15, GPIO_NUM_16, GPIO_NUM_17, GPIO_NUM_18
};

// Column pins are inputs. Pressing a key connects a column to the active row.
static const gpio_num_t col_pins[COLS] = {
       GPIO_NUM_10, GPIO_NUM_11, GPIO_NUM_12, GPIO_NUM_13
};

// Maps the physical keypad row/column positions to printed key characters.
// scan_keypad indexes this array as key_map[row][col].
static const char key_map[COLS][ROWS] = {
    {'1', '2', '3', 'A'},
    {'4', '5', '6', 'B'},
    {'7', '8', '9', 'C'},
    {'*', '0', '#', 'D'}
};

// Set all three RGB channels in one operation. The boolean values mean which
// channels should be electrically active, not the exact GPIO voltage level.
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
    // Build masks of GPIO numbers because ESP-IDF configures grouped pins.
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

    // Configure red, green, and blue pins as outputs.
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

    // Rows are outputs; they will be pulsed low one at a time during scanning.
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

    // Columns are inputs with pull-ups. With no key pressed, they normally read high.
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

    // Start with every row inactive/high. A key press will not be detected until
    // the scan function activates one row at a time.
    for (int i = 0; i < ROWS; i++) {
        err = gpio_set_level(row_pins[i], 1);
        if (err != ESP_OK) {
            return err;
        }
    }

    // Ensure the RGB LED starts in the off state.
    return rgb_off();
}

// Perform one immediate hardware scan and return the first pressed key.
// '\0' means that no key is currently being pressed.
static char scan_keypad(void)
{
    for (int row = 0; row < ROWS; row++) {
        // Activate this row. Pull-ups make all columns high until a key grounds one.
        ESP_ERROR_CHECK(gpio_set_level(row_pins[row], 0));

        for (int col = 0; col < COLS; col++) {
            if (gpio_get_level(col_pins[col]) == 0) {
                char key = key_map[row][col];

                // Restore the row before returning to avoid leaving it active.
                ESP_ERROR_CHECK(gpio_set_level(row_pins[row], 1));
                return key;
            }
        }

        // No key was detected in this row, so deactivate it before checking the next.
        ESP_ERROR_CHECK(gpio_set_level(row_pins[row], 1));
    }

    return '\0';
}

// Return a key once only after its reading has remained stable for the debounce time.
char keypad_get_key(void)
{
    // Static variables preserve state between calls to this function.
    static char candidate_key;
    static char stable_key;
    static int64_t candidate_since_us;

    char raw_key = scan_keypad();
    int64_t now_us = esp_timer_get_time();

    // A change restarts the debounce timer. Releasing the key to '\0' also changes
    // candidate_key, allowing another press to be detected later.
    if (raw_key != candidate_key) {
        candidate_key = raw_key;
        candidate_since_us = now_us;
        return '\0';
    }

    // Accept the candidate if it differs from the last stable key and has remained
    // unchanged longer than the debounce interval.
    if (raw_key != stable_key &&
        now_us - candidate_since_us >= KEYPAD_DEBOUNCE_US) {
        stable_key = raw_key;
        return stable_key;
    }

    return '\0';
}

// Public wrappers provide named, easier-to-read RGB states to main.c.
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

// Turn all RGB channels off. For a common-anode LED, this means writing logic 1.
esp_err_t rgb_off(void)
{
    return set_rgb(false, false, false);
}
