#ifndef I2C_DEVICES_H
#define I2C_DEVICES_H

#include "esp_err.h"

typedef struct {
    float accel_g[3];
    float gyro_dps[3];
    float temperature_c;
} mpu6050_data_t;

esp_err_t i2c_devices_init(void);
esp_err_t lcd1602_init(void);
esp_err_t lcd1602_show(const char *line1, const char *line2);
esp_err_t mpu6050_init(void);
esp_err_t mpu6050_read(mpu6050_data_t *data);

#endif
