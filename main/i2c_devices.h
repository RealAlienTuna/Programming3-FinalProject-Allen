#ifndef I2C_DEVICES_H
#define I2C_DEVICES_H

#include "esp_err.h"

// Converted MPU-6050 measurements shared with the application.
typedef struct {
    // Acceleration for X, Y, and Z in g units.
    float accel_g[3];

    // Angular velocity for X, Y, and Z in degrees per second.
    float gyro_dps[3];

    // Internal sensor temperature in degrees Celsius.
    float temperature_c;
} mpu6050_data_t;

// Configure the ESP32 I2C controller and scan for attached devices.
esp_err_t i2c_devices_init(void);

// Initialize the LCD1602 backpack and controller.
esp_err_t lcd1602_init(void);

// Write text to LCD line 1 and line 2.
esp_err_t lcd1602_show(const char *line1, const char *line2);

// Verify and configure the MPU-6050 sensor.
esp_err_t mpu6050_init(void);

// Read, convert, and store all supported MPU-6050 measurements.
esp_err_t mpu6050_read(mpu6050_data_t *data);

#endif
