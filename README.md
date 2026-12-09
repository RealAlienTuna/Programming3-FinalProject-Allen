# Programming 3 (`243-CD3-HR`) — Smart Authentication System

## 1. Student Information

| Field | Details |
| :--- | :--- |
| **Student Name** | `[Add your full name]` |
| **Course & Semester** | Programming 3 (`243-CD3-HR`) — Fall 2026 |
| **Board & Framework** | ESP32-S3-DevKitC-1, ESP-IDF, C, FreeRTOS |

## 2. Project Overview

This project is a keypad-based authentication demonstration built around an ESP32-S3. A 4×4 keypad accepts a four-digit PIN and the LCD1602 displays one asterisk per entered digit. The RGB LED indicates the ready, granted, and denied states. After a successful entry, the LCD displays readings from an MPU-6050 accelerometer, gyroscope, and temperature sensor over a shared I²C bus.

The MPU-6050 connects directly to the 3.3 V I²C bus on GPIO 38/37. The 5 V LCD1602 I²C backpack connects through two 2N7000 bidirectional level-shifter circuits. All power-supply grounds must be connected together.

> This is a coursework demonstration, not production authentication. The demo PIN is stored in source code and keypad presses are logged to the serial console.

## 3. Hardware Components & GPIO Pinout

| Component | Pin / Signal | ESP32-S3 GPIO | Power / Notes |
| :--- | :--- | :--- | :--- |
| Shared I²C bus | SDA, 3.3 V side | `GPIO 38` | Shared with MPU-6050 and low side of LCD level shifter |
| Shared I²C bus | SCL, 3.3 V side | `GPIO 37` | Shared with MPU-6050 and low side of LCD level shifter |
| MPU-6050 | SDA / SCL | `GPIO 38` / `GPIO 37` | `3.3 V`; I²C address `0x68`; AD0 to GND |
| LCD1602 I²C backpack | SDA / SCL | Via level shifter | `5 V`; common ground; typical address `0x27` or `0x3F` |
| 2N7000 level shifter | SDA and SCL channels | Between 3.3 V and 5 V bus sides | Two MOSFETs and four 10 kΩ pull-ups; verify MOSFET pinout against its datasheet |
| RGB LED | Red | `GPIO 6` | Firmware configured for common-anode LED; use a current-limiting resistor per channel |
| RGB LED | Green | `GPIO 5` | Firmware configured for common-anode LED; use a current-limiting resistor per channel |
| RGB LED | Blue | `GPIO 4` | Firmware configured for common-anode LED; use a current-limiting resistor per channel |
| 4×4 keypad | Rows 1–4 | `GPIO 15`, `GPIO 16`, `GPIO 17`, `GPIO 18` | Row order must match the keypad connector |
| 4×4 keypad | Columns 1–4 | `GPIO 10`, `GPIO 11`, `GPIO 12`, `GPIO 13` | Column order must match the keypad connector |

Keep the ESP32 I²C side at 3.3 V. Do not connect a 5 V pull-up directly to an ESP32 GPIO. The ESP32, LCD supply, and level-shifter circuit need a shared ground.

## 4. Firmware Architecture

- `main/main.c` — Startup, PIN-entry loop, password masking, access result, and sensor display sequence.
- `main/io_hal.h` and `main/io_hal.c` — GPIO setup, 4×4 keypad scanning and debounce, and RGB LED helpers.
- `main/i2c_devices.h` and `main/i2c_devices.c` — Shared I²C setup and scan, LCD1602 backpack driver, and MPU-6050 initialization and readings.
- `main/CMakeLists.txt` — Registers the project source files and ESP-IDF component dependencies.
- `CMakeLists.txt` — ESP-IDF project configuration.

## 5. Circuit Photo

Add a clear photo of the completed breadboard circuit to `images/circuit.jpg` and update the link if the filename differs.

![Working breadboard circuit](images/circuit.jpg)

## 6. Working Project Demo Video

Record a 30–60 second demonstration showing:

1. Power-up prompt and blue ready LED.
2. Incorrect PIN, red LED, and access-denied message.
3. Correct PIN, green LED, access-granted message, and MPU-6050 readings on the LCD and serial monitor.
4. Return to the password prompt.

- **Demo video link:** `[Add a shareable video link]`

## 7. Build and Flash

1. Open this folder in VS Code with the ESP-IDF extension installed.
2. Set the target to `esp32s3`.
3. Build, flash, and open the serial monitor using the ESP-IDF extension.

The project uses ESP-IDF 5.2.2 in the development environment. The generated `build/` directory and local `sdkconfig` are ignored by Git; configure the target and build for your own ESP-IDF installation.

## 8. Test Summary & Reflection

- **Tests passed:** `[Record the tests you completed]`
- **Biggest challenge solved:** The keypad GPIO order and shared I²C ground connections required debugging. Connecting the breadboard ground rails together gave the ESP32, LCD supply, and level shifter a common reference so the LCD could communicate.
- **Key takeaway:** `[Add what you learned about the multi-file HAL, I²C, and MOSFET level shifting]`