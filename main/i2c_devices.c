// -----------------------------------------------------------------------------
// I2C device support
// -----------------------------------------------------------------------------
// This file configures the ESP32 I2C bus and implements the LCD1602 and
// MPU-6050 protocols. Both devices share GPIO 38 (SDA) and GPIO 37 (SCL).
#include "i2c_devices.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "driver/gpio.h"
#include "driver/i2c.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// I2C controller, electrical pins, clock speed, and maximum transaction timeout.
#define I2C_PORT I2C_NUM_0
#define I2C_SDA_GPIO GPIO_NUM_38
#define I2C_SCL_GPIO GPIO_NUM_37
#define I2C_FREQUENCY_HZ 100000
#define I2C_TIMEOUT_MS 100

// Known LCD I2C backpack addresses and output-bit assignments.
#define LCD_ADDRESS_PRIMARY 0x27
#define LCD_ADDRESS_ALTERNATE 0x3F
#define LCD_BACKLIGHT 0x08
#define LCD_ENABLE 0x04
#define LCD_REGISTER_SELECT 0x01

// MPU-6050 address and the registers used by this application.
#define MPU6050_ADDRESS 0x68
#define MPU6050_REG_ACCEL_XOUT_H 0x3B
#define MPU6050_REG_PWR_MGMT_1 0x6B
#define MPU6050_REG_ACCEL_CONFIG 0x1C
#define MPU6050_REG_GYRO_CONFIG 0x1B
#define MPU6050_REG_WHO_AM_I 0x75

// State found or configured during initialization.
static uint8_t lcd_address;
static uint8_t lcd_detected_address;
static bool lcd_ready;
static const char *TAG = "i2c_devices";

// Ask one I2C address whether it acknowledges a write operation.
// If successful, a device is present at that address.
static esp_err_t probe_i2c_address(uint8_t address)
{
    i2c_cmd_handle_t command = i2c_cmd_link_create();
    if (command == NULL) {
        return ESP_ERR_NO_MEM;
    }

    esp_err_t err = i2c_master_start(command);
    if (err == ESP_OK) {
        err = i2c_master_write_byte(
            command, (address << 1) | I2C_MASTER_WRITE, true);
    }
    if (err == ESP_OK) {
        err = i2c_master_stop(command);
    }
    if (err == ESP_OK) {
        err = i2c_master_cmd_begin(
            I2C_PORT, command, pdMS_TO_TICKS(I2C_TIMEOUT_MS));
    }

    i2c_cmd_link_delete(command);
    return err;
}

// Scan the usable 7-bit I2C address range and print responding devices.
// Addresses in the LCD backpack ranges are remembered as possible LCD candidates.
static void log_i2c_devices(void)
{
    unsigned int device_count = 0;

    for (uint8_t address = 0x08; address < 0x78; address++) {
        esp_err_t err = probe_i2c_address(address);
        if (err == ESP_OK) {
            ESP_LOGI(TAG, "I2C device acknowledged at 0x%02X", address);
            if (lcd_detected_address == 0 &&
                ((address >= 0x20 && address <= 0x27) ||
                 (address >= 0x38 && address <= 0x3F))) {
                lcd_detected_address = address;
            }
            device_count++;
        } else if (err == ESP_ERR_NO_MEM) {
            ESP_LOGE(TAG, "Could not allocate I2C scan command");
            return;
        }
    }

    if (device_count == 0) {
        ESP_LOGE(TAG, "I2C scan found no responding devices on GPIO 38/37");
    } else {
        ESP_LOGI(TAG, "I2C scan found %u device(s)", device_count);
    }
}

esp_err_t i2c_devices_init(void)
{
    // Configure controller 0 for master operation at 100 kHz using the pull-ups
    // already enabled on the ESP32 pins.
    i2c_config_t config = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = I2C_SDA_GPIO,
        .scl_io_num = I2C_SCL_GPIO,
        .sda_pullup_en = GPIO_PULLUP_ENABLE,
        .scl_pullup_en = GPIO_PULLUP_ENABLE,
        .master.clk_speed = I2C_FREQUENCY_HZ,
        .clk_flags = 0
    };

    esp_err_t err = i2c_param_config(I2C_PORT, &config);
    if (err != ESP_OK) {
        return err;
    }

    err = i2c_driver_install(I2C_PORT, config.mode, 0, 0, 0);
    if (err == ESP_OK) {
        log_i2c_devices();
    }
    return err;
}

// Write one byte to the LCD backpack. The backpack maps these outputs to the
// LCD controller pins.
static esp_err_t lcd_write_expander(uint8_t value)
{
    return i2c_master_write_to_device(
        I2C_PORT,
        lcd_address,
        &value,
        1,
        pdMS_TO_TICKS(I2C_TIMEOUT_MS));
}

// Send one 4-bit LCD nibble. The register-select bit distinguishes command
// bytes from character bytes, while the enable bit creates a read pulse.
static esp_err_t lcd_send_nibble(uint8_t nibble, bool register_select)
{
    uint8_t value = (nibble & 0xF0) | LCD_BACKLIGHT;
    if (register_select) {
        value |= LCD_REGISTER_SELECT;
    }

    esp_err_t err = lcd_write_expander(value);
    if (err != ESP_OK) {
        return err;
    }

    err = lcd_write_expander(value | LCD_ENABLE);
    if (err != ESP_OK) {
        return err;
    }

    return lcd_write_expander(value);
}

// Convert one full 8-bit LCD byte into two 4-bit transfers.
static esp_err_t lcd_write_byte(uint8_t value, bool register_select)
{
    esp_err_t err = lcd_send_nibble(value & 0xF0, register_select);
    if (err != ESP_OK) {
        return err;
    }

    return lcd_send_nibble((uint8_t)(value << 4), register_select);
}

// Write a command byte to the LCD controller. Clear and home commands need a
// slightly longer delay because they move or reset internal controller state.
static esp_err_t lcd_command(uint8_t command)
{
    esp_err_t err = lcd_write_byte(command, false);
    if (err == ESP_OK && (command == 0x01 || command == 0x02)) {
        vTaskDelay(pdMS_TO_TICKS(2));
    }
    return err;
}

esp_err_t lcd1602_init(void)
{
    uint8_t probe = LCD_BACKLIGHT;

    // Try the address discovered by the I2C scan first, then common backpack addresses.
    uint8_t candidates[] = {
        lcd_detected_address,
        LCD_ADDRESS_PRIMARY,
        LCD_ADDRESS_ALTERNATE
    };
    esp_err_t err = ESP_FAIL;
    bool backpack_found = false;

    for (size_t i = 0; i < sizeof(candidates) / sizeof(candidates[0]); i++) {
        if (candidates[i] == 0 ||
            (i > 0 && candidates[i] == candidates[0]) ||
            (i > 1 && candidates[i] == candidates[1])) {
            continue;
        }

        lcd_address = candidates[i];
        err = i2c_master_write_to_device(
            I2C_PORT, lcd_address, &probe, 1, pdMS_TO_TICKS(I2C_TIMEOUT_MS));
        if (err == ESP_OK) {
            backpack_found = true;
            break;
        }
        ESP_LOGW(TAG, "LCD probe at 0x%02X failed: %s",
                 lcd_address, esp_err_to_name(err));
    }
    if (!backpack_found) {
        ESP_LOGE(TAG, "No LCD backpack acknowledged on I2C");
        return err;
    }
    ESP_LOGI(TAG, "LCD backpack responding at 0x%02X", lcd_address);

    // Give the LCD time to leave reset, then wake it and switch it to 4-bit mode.
    vTaskDelay(pdMS_TO_TICKS(50));
    err = lcd_send_nibble(0x30, false);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "LCD initialization failed during 4-bit wakeup: %s",
                 esp_err_to_name(err));
        return err;
    }
    vTaskDelay(pdMS_TO_TICKS(5));

    err = lcd_send_nibble(0x30, false);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "LCD initialization failed during 4-bit wakeup: %s",
                 esp_err_to_name(err));
        return err;
    }
    vTaskDelay(pdMS_TO_TICKS(1));

    err = lcd_send_nibble(0x30, false);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "LCD initialization failed during 4-bit wakeup: %s",
                 esp_err_to_name(err));
        return err;
    }
    err = lcd_send_nibble(0x20, false);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "LCD failed switching to 4-bit mode: %s",
                 esp_err_to_name(err));
        return err;
    }

    // 0x28: 4-bit, 2-line display, 5x8 font.
    err = lcd_command(0x28);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "LCD function-set command failed: %s", esp_err_to_name(err));
        return err;
    }

    // 0x0C: display on, cursor off, blinking off.
    err = lcd_command(0x0C);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "LCD display-on command failed: %s", esp_err_to_name(err));
        return err;
    }

    // 0x06: move the cursor right after each character.
    err = lcd_command(0x06);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "LCD entry-mode command failed: %s", esp_err_to_name(err));
        return err;
    }

    // Clear all pixels and reset the cursor position.
    err = lcd_command(0x01);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "LCD clear command failed: %s", esp_err_to_name(err));
        return err;
    }

    lcd_ready = true;
    return ESP_OK;
}

// Move to one of the LCD's 16-character lines and write up to 16 characters.
// Missing characters are replaced with spaces so stale text is erased.
static esp_err_t lcd_write_line(uint8_t address, const char *text)
{
    esp_err_t err = lcd_command(address);
    if (err != ESP_OK) {
        return err;
    }

    const char *cursor = text;
    for (int i = 0; i < 16; i++) {
        char character = ' ';
        if (cursor != NULL && *cursor != '\0') {
            character = *cursor++;
        }
        err = lcd_write_byte((uint8_t)character, true);
        if (err != ESP_OK) {
            return err;
        }
    }

    return ESP_OK;
}

esp_err_t lcd1602_show(const char *line1, const char *line2)
{
    if (!lcd_ready) {
        return ESP_ERR_INVALID_STATE;
    }

    // 0x80 starts line 1 and 0xC0 starts line 2.
    esp_err_t err = lcd_write_line(0x80, line1);
    if (err != ESP_OK) {
        return err;
    }

    return lcd_write_line(0xC0, line2);
}

// Write a register number and value to an I2C sensor register.
static esp_err_t mpu6050_write_register(uint8_t register_address, uint8_t value)
{
    uint8_t data[2] = {register_address, value};
    return i2c_master_write_to_device(
        I2C_PORT,
        MPU6050_ADDRESS,
        data,
        sizeof(data),
        pdMS_TO_TICKS(I2C_TIMEOUT_MS));
}

esp_err_t mpu6050_init(void)
{
    // Read WHO_AM_I to verify that the expected MPU-6050 family device responds.
    uint8_t identity_register = MPU6050_REG_WHO_AM_I;
    uint8_t identity = 0;
    esp_err_t err = i2c_master_write_read_device(
        I2C_PORT,
        MPU6050_ADDRESS,
        &identity_register,
        1,
        &identity,
        1,
        pdMS_TO_TICKS(I2C_TIMEOUT_MS));
    if (err != ESP_OK) {
        return err;
    }

    // 0x68 is the device address stored in WHO_AM_I on this sensor.
    if (identity != MPU6050_ADDRESS) {
        return ESP_ERR_NOT_FOUND;
    }

    // Wake the sensor, then configure its default ±2 g and ±250 dps ranges.
    err = mpu6050_write_register(MPU6050_REG_PWR_MGMT_1, 0x00);
    if (err != ESP_OK) {
        return err;
    }
    err = mpu6050_write_register(MPU6050_REG_ACCEL_CONFIG, 0x00);
    if (err != ESP_OK) {
        return err;
    }

    return mpu6050_write_register(MPU6050_REG_GYRO_CONFIG, 0x00);
}

// Combine a high byte and low byte into a signed 16-bit sensor sample.
static int16_t read_signed_word(const uint8_t *bytes)
{
    return (int16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

esp_err_t mpu6050_read(mpu6050_data_t *data)
{
    if (data == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    // Starting at ACCEL_XOUT_H causes the sensor to provide 14 contiguous bytes:
    // three accelerations, temperature, and three angular velocities.
    uint8_t register_address = MPU6050_REG_ACCEL_XOUT_H;
    uint8_t bytes[14];
    esp_err_t err = i2c_master_write_read_device(
        I2C_PORT,
        MPU6050_ADDRESS,
        &register_address,
        1,
        bytes,
        sizeof(bytes),
        pdMS_TO_TICKS(I2C_TIMEOUT_MS));
    if (err != ESP_OK) {
        return err;
    }

    for (int axis = 0; axis < 3; axis++) {
        // ±2 g sensitivity: 16384 raw units per g.
        data->accel_g[axis] = read_signed_word(&bytes[axis * 2]) / 16384.0f;

        // ±250 dps sensitivity: 131 raw units per degree per second.
        data->gyro_dps[axis] = read_signed_word(&bytes[8 + axis * 2]) / 131.0f;
    }

    // MPU-6050 temperature formula: raw/340 + 36.53 degrees Celsius.
    int16_t raw_temperature = read_signed_word(&bytes[6]);
    data->temperature_c = raw_temperature / 340.0f + 36.53f;
    return ESP_OK;
}
