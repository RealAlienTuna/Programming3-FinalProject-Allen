// -----------------------------------------------------------------------------
// Authentication application flow
// -----------------------------------------------------------------------------
// This file controls the overall program: keypad input, PIN validation, LCD
// messages, RGB status light, and display of MPU-6050 sensor pages.
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "esp_timer.h"

#include "i2c_devices.h"
#include "io_hal.h"

// The PIN expected by this example and the number of digits it contains.
#define PIN_CODE "1234"
#define PIN_LENGTH 4

// Print a health/status message once every second.
#define STATUS_LOG_INTERVAL_US 1000000

// Keep each MPU-6050 information page on the LCD for three seconds.
#define SENSOR_PAGE_DURATION_MS 3000

static const char *TAG = "authentication";

// These flags prevent the main loop from using hardware that failed to initialize.
static bool display_ready;
static bool sensor_ready;

// Update both LCD lines through one helper. If the LCD stops responding, mark
// it unavailable so later writes do not continue using the failed device.
static void display_lines(const char *line1, const char *line2)
{
    if (!display_ready) {
        return;
    }

    esp_err_t err = lcd1602_show(line1, line2);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "LCD update failed: %s", esp_err_to_name(err));
        display_ready = false;
    }
}

// Show the password prompt and replace entered digits with asterisks. This
// lets the keypad collect digits without revealing the PIN on the LCD.
static void show_idle_prompt(size_t digits_entered)
{
    char masked_pin[PIN_LENGTH + 1] = {0};
    for (size_t i = 0; i < digits_entered && i < PIN_LENGTH; i++) {
        masked_pin[i] = '*';
    }

    display_lines("Input Password:", masked_pin);
}

// Format one MPU-6050 sensor page for the 16-character LCD lines.
static void show_sensor_page(int page)
{
    if (!sensor_ready) {
        display_lines("MPU-6050", "Unavailable");
        vTaskDelay(pdMS_TO_TICKS(SENSOR_PAGE_DURATION_MS));
        return;
    }

    mpu6050_data_t data;
    esp_err_t err = mpu6050_read(&data);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "MPU-6050 read failed: %s", esp_err_to_name(err));
        display_lines("MPU-6050 read", "failed");
        sensor_ready = false;
        vTaskDelay(pdMS_TO_TICKS(SENSOR_PAGE_DURATION_MS));
        return;
    }

    char line1[17];
    char line2[17];
    switch (page) {
    case 0:
        // Page 0: acceleration in g units on all three axes.
        snprintf(line1, sizeof(line1), "AX:%+.1f Y:%+.1f",
                 data.accel_g[0], data.accel_g[1]);
        snprintf(line2, sizeof(line2), "AZ:%+.2f g", data.accel_g[2]);
        ESP_LOGI(TAG, "Accel (g): X=%.2f Y=%.2f Z=%.2f",
                 data.accel_g[0], data.accel_g[1], data.accel_g[2]);
        break;
    case 1:
        // Page 1: angular rotation in degrees per second.
        snprintf(line1, sizeof(line1), "GX:%+.0f GY:%+.0f",
                 data.gyro_dps[0], data.gyro_dps[1]);
        snprintf(line2, sizeof(line2), "GZ:%+.0f dps", data.gyro_dps[2]);
        ESP_LOGI(TAG, "Gyro (dps): X=%.1f Y=%.1f Z=%.1f",
                 data.gyro_dps[0], data.gyro_dps[1], data.gyro_dps[2]);
        break;
    default:
        // Page 2: the sensor's internal temperature reading.
        snprintf(line1, sizeof(line1), "Temp: %.2f C", data.temperature_c);
        line2[0] = '\0';
        ESP_LOGI(TAG, "Temperature: %.2f C", data.temperature_c);
        break;
    }

    display_lines(line1, line2);
    vTaskDelay(pdMS_TO_TICKS(SENSOR_PAGE_DURATION_MS));
}

// Correct PIN: show green, confirm access, then briefly present sensor data.
static void handle_access_granted(void)
{
    ESP_LOGI(TAG, "Access Granted");
    ESP_ERROR_CHECK(rgb_green());
    display_lines("Access Granted!", "");
    vTaskDelay(pdMS_TO_TICKS(5000));

    ESP_ERROR_CHECK(rgb_off());
    for (int page = 0; page < 3; page++) {
        show_sensor_page(page);
    }
}

// Incorrect PIN: show red briefly and report the failure.
static void handle_access_denied(void)
{
    ESP_LOGI(TAG, "Access Denied");
    ESP_ERROR_CHECK(rgb_red());
    display_lines("Access Denied!", "");
    vTaskDelay(pdMS_TO_TICKS(2000));
}

// The asterisk key clears entered digits. Blue provides visual feedback.
static void handle_clear(void)
{
    ESP_LOGI(TAG, "PIN entry cleared.");
    ESP_ERROR_CHECK(rgb_blue());
    display_lines("Cleared!", "");
    vTaskDelay(pdMS_TO_TICKS(1000));
}

void app_main(void)
{
    // Initialize GPIO-based hardware first, then the shared I2C bus and devices.
    ESP_ERROR_CHECK(io_hal_init());
    ESP_ERROR_CHECK(i2c_devices_init());

    esp_err_t err = lcd1602_init();
    if (err == ESP_OK) {
        display_ready = true;
    } else {
        ESP_LOGE(TAG, "LCD initialization failed: %s", esp_err_to_name(err));
    }

    err = mpu6050_init();
    if (err == ESP_OK) {
        sensor_ready = true;
    } else {
        ESP_LOGE(TAG, "MPU-6050 initialization failed: %s", esp_err_to_name(err));
    }

    // Blue means the system is ready and waiting for PIN digits.
    ESP_ERROR_CHECK(rgb_blue());
    show_idle_prompt(0);
    ESP_LOGI(TAG, "System running...");

    // Buffer containing the PIN currently entered from the keypad.
    char entered_pin[PIN_LENGTH + 1] = {0};
    size_t digits_entered = 0;
    int64_t last_status_log_us = esp_timer_get_time();

    // This loop polls the debounced keypad every 20 ms until power is removed.
    while (true) {
        char key = keypad_get_key();
        if (key != '\0') {
            ESP_LOGI(TAG, "Keypad detected: %c", key);
        }

        // '*' clears the PIN and does not count as one of the four digits.
        if (key == '*') {
            memset(entered_pin, 0, sizeof(entered_pin));
            digits_entered = 0;
            handle_clear();
            show_idle_prompt(0);
        } else if (key >= '0' && key <= '9' && digits_entered < PIN_LENGTH) {
            // Store the key and mask it on the LCD as an asterisk.
            entered_pin[digits_entered++] = key;
            entered_pin[digits_entered] = '\0';
            printf("* ");
            fflush(stdout);
            show_idle_prompt(digits_entered);

            // Once four digits are collected, immediately validate the PIN.
            if (digits_entered == PIN_LENGTH) {
                if (strcmp(entered_pin, PIN_CODE) == 0) {
                    handle_access_granted();
                } else {
                    handle_access_denied();
                }

                // Reset so a new user can begin entering a new PIN.
                memset(entered_pin, 0, sizeof(entered_pin));
                digits_entered = 0;
                ESP_ERROR_CHECK(rgb_blue());
                show_idle_prompt(0);
                printf("\nEnter Key Code:\n");
            }
        }

        // Periodically write a status message to keep the serial monitor active.
        int64_t now_us = esp_timer_get_time();
        if (now_us - last_status_log_us >= STATUS_LOG_INTERVAL_US) {
            ESP_LOGI(TAG, "System running...");
            last_status_log_us = now_us;
        }

        // Yield for 20 ms before scanning the keypad again.
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}
