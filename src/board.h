// Pin map and fixed facts for the Waveshare ESP32-S3-ePaper-3.97 board.
#pragma once

#define LALTERN_NAME "Laltern"
#define LALTERN_VERSION "1.2.0"

// 3.97" e-paper, 800 x 480, one bit per pixel.
#define EPD_W 800
#define EPD_H 480
#define EPD_STRIDE (EPD_W / 8)
#define EPD_BYTES (EPD_STRIDE * EPD_H)

#define PIN_EPD_SCK 11
#define PIN_EPD_MOSI 12
#define PIN_EPD_CS 10
#define PIN_EPD_DC 9
#define PIN_EPD_RST 46
#define PIN_EPD_BUSY 3

// Buttons: active low with pull-ups.
#define PIN_BTN_UP 4
#define PIN_BTN_PRESS 5
#define PIN_BTN_DOWN 6
#define PIN_BTN_BOOT 0

// microSD on SDMMC.
#define PIN_SD_CLK 16
#define PIN_SD_CMD 17
#define PIN_SD_D0 15
#define PIN_SD_D1 7
#define PIN_SD_D2 8
#define PIN_SD_D3 18

// Shared I2C bus (power management chip, clock, sensors, audio codec).
#define PIN_I2C_SDA 41
#define PIN_I2C_SCL 42
#define PMU_ADDR 0x34
