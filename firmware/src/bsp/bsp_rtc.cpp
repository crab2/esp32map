#include "bsp_rtc.h"
#include "bsp_i2c.h"
#include "bsp_pins.h"
#include <Arduino.h>

namespace bsp {

constexpr uint8_t REG_CTRL1  = 0x00;
constexpr uint8_t REG_SECOND = 0x04;
constexpr uint16_t YEAR_BASE = 2000;

static bool s_rtcReady = false;

static uint8_t decToBcd(uint8_t v) {
    return static_cast<uint8_t>(((v / 10) << 4) | (v % 10));
}

static uint8_t bcdToDec(uint8_t v) {
    return static_cast<uint8_t>(((v >> 4) * 10) + (v & 0x0F));
}

bool rtcInit() {
    // Normal run mode, 24h, 12.5pF load capacitance (matches Waveshare PCF85063 driver)
    if (!i2cWriteByte(ADDR_PCF85063, REG_CTRL1, 0x01)) {
        Serial.println("[RTC] PCF85063 not found");
        s_rtcReady = false;
        return false;
    }
    s_rtcReady = true;
    Serial.println("[RTC] PCF85063 initialized");
    return true;
}

bool rtcIsReady() {
    return s_rtcReady;
}

bool rtcRead(DateTime& out) {
    if (!s_rtcReady) {
        out.valid = false;
        return false;
    }
    uint8_t buf[7] = {0};
    if (!i2cReadReg(ADDR_PCF85063, REG_SECOND, buf, sizeof(buf))) {
        out.valid = false;
        return false;
    }
    out.second  = bcdToDec(buf[0] & 0x7F);
    out.minute  = bcdToDec(buf[1] & 0x7F);
    out.hour    = bcdToDec(buf[2] & 0x3F);
    out.day     = bcdToDec(buf[3] & 0x3F);
    out.weekday = bcdToDec(buf[4] & 0x07);
    out.month   = bcdToDec(buf[5] & 0x1F);
    out.year    = static_cast<uint16_t>(bcdToDec(buf[6]) + YEAR_BASE);
    out.valid   = (out.month >= 1 && out.month <= 12 && out.day >= 1 && out.day <= 31 && out.hour < 24 && out.minute < 60);
    return out.valid;
}

bool rtcSet(const DateTime& dt) {
    if (!s_rtcReady) return false;
    uint16_t y = dt.year >= YEAR_BASE ? (dt.year - YEAR_BASE) : 26;
    if (y > 99) y = 99;
    uint8_t buf[7] = {
        decToBcd(dt.second % 60),
        decToBcd(dt.minute % 60),
        decToBcd(dt.hour % 24),
        decToBcd(dt.day),
        decToBcd(dt.weekday % 7),
        decToBcd(dt.month),
        decToBcd(static_cast<uint8_t>(y)),
    };
    return i2cWriteReg(ADDR_PCF85063, REG_SECOND, buf, sizeof(buf));
}

}  // namespace bsp
