# Register this project's main ESP-IDF component.
# Source files provide the application loop, GPIO keypad/RGB code, and I2C devices.
idf_component_register(
    SRCS "main.c" "io_hal.c" "i2c_devices.c"
    INCLUDE_DIRS "."

    # GPIO/I2C APIs come from driver; high-resolution timing uses esp_timer.
    REQUIRES driver esp_timer
)
