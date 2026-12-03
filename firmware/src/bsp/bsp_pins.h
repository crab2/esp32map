#pragma once

#include <stdint.h>

// ============================================================================
// Waveshare ESP32-S3-LCD-1.85 (SKU 28511, V1 / V2 / V2.1) Verified Pin Map
// Reference: https://docs.waveshare.net/ESP32-S3-LCD-1.85/
// ============================================================================

// Shared I2C Bus (TCA9554PWR 0x20, PCF85063 0x51, QMI8658 0x6B)
constexpr int PIN_I2C_SCL          = 10;
constexpr int PIN_I2C_SDA          = 11;
constexpr uint32_t I2C_FREQ_HZ     = 400000;

constexpr uint8_t ADDR_TCA9554     = 0x20;
constexpr uint8_t ADDR_PCF85063    = 0x51;
constexpr uint8_t ADDR_QMI8658     = 0x6B;

// TCA9554PWR 1-indexed EXIO channels (matches Waveshare official BSP)
constexpr uint8_t EXIO_LCD_RST     = 2;  // EXIO2 -> ST77916 hardware reset
constexpr uint8_t EXIO_SD_CS       = 3;  // EXIO3 -> MicroSD chip select
constexpr uint8_t EXIO_IMU_INT2    = 4;  // EXIO4 -> QMI8658 INT2
constexpr uint8_t EXIO_IMU_INT1    = 5;  // EXIO5 -> QMI8658 INT1

// ST77916 360x360 Circular IPS QSPI LCD
constexpr int LCD_WIDTH            = 360;
constexpr int LCD_HEIGHT           = 360;
constexpr int PIN_LCD_SCK          = 40;
constexpr int PIN_LCD_CS           = 21;
constexpr int PIN_LCD_DATA0        = 46;
constexpr int PIN_LCD_DATA1        = 45;
constexpr int PIN_LCD_DATA2        = 42;
constexpr int PIN_LCD_DATA3        = 41;
constexpr int PIN_LCD_TE           = 18;
constexpr int PIN_LCD_BL           = 5;

// Power Control, Battery ADC & Buttons
constexpr int PIN_PWR_KEY_IN       = 6;  // Active LOW hardware power button
constexpr int PIN_PWR_LATCH        = 7;  // Drive HIGH on boot to keep battery power latched
constexpr int PIN_BAT_ADC          = 8;  // 200K/100K divider (x3.0), offset 0.990476
constexpr int PIN_BOOT_KEY         = 0;  // Active LOW BOOT button (side probe key)

// RTC Interrupt
constexpr int PIN_RTC_INT          = 9;

// PCM5101A I2S Audio DAC (onboard 8Ohm 2W speaker header)
constexpr int PIN_I2S_DOUT         = 47;
constexpr int PIN_I2S_BCLK         = 48;
constexpr int PIN_I2S_LRCK         = 38;

// Firmware Version
constexpr uint8_t FW_VERSION_MAJOR = 1;
constexpr uint8_t FW_VERSION_MINOR = 0;
