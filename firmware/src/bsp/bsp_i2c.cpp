#include "bsp_i2c.h"
#include "bsp_pins.h"
#include <Arduino.h>
#include <Wire.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

namespace bsp {

static SemaphoreHandle_t s_i2cMutex = nullptr;
static bool s_i2cReady = false;

bool i2cInit() {
    if (s_i2cReady) return true;
    s_i2cMutex = xSemaphoreCreateMutex();
    bool ok = Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, I2C_FREQ_HZ);
    Wire.setTimeOut(50);
    s_i2cReady = ok;
    return ok;
}

static bool lockBus() {
    if (!s_i2cMutex) return false;
    return xSemaphoreTake(s_i2cMutex, pdMS_TO_TICKS(100)) == pdTRUE;
}

static void unlockBus() {
    if (s_i2cMutex) xSemaphoreGive(s_i2cMutex);
}

bool i2cProbe(uint8_t devAddr) {
    if (!lockBus()) return false;
    Wire.beginTransmission(devAddr);
    uint8_t err = Wire.endTransmission(true);
    unlockBus();
    return err == 0;
}

bool i2cWriteReg(uint8_t devAddr, uint8_t regAddr, const uint8_t* data, size_t len) {
    if (!lockBus()) return false;
    Wire.beginTransmission(devAddr);
    Wire.write(regAddr);
    for (size_t i = 0; i < len; ++i) {
        Wire.write(data[i]);
    }
    uint8_t err = Wire.endTransmission(true);
    unlockBus();
    return err == 0;
}

bool i2cReadReg(uint8_t devAddr, uint8_t regAddr, uint8_t* data, size_t len) {
    if (!lockBus()) return false;
    Wire.beginTransmission(devAddr);
    Wire.write(regAddr);
    uint8_t err = Wire.endTransmission(false);
    if (err != 0) {
        // Fallback stop+start for chips that prefer non-repeated start
        Wire.beginTransmission(devAddr);
        Wire.write(regAddr);
        err = Wire.endTransmission(true);
        if (err != 0) {
            unlockBus();
            return false;
        }
    }
    size_t got = Wire.requestFrom(static_cast<int>(devAddr), static_cast<int>(len), static_cast<int>(true));
    if (got < len) {
        while (Wire.available()) Wire.read();
        unlockBus();
        return false;
    }
    for (size_t i = 0; i < len; ++i) {
        data[i] = static_cast<uint8_t>(Wire.read());
    }
    unlockBus();
    return true;
}

bool i2cWriteByte(uint8_t devAddr, uint8_t regAddr, uint8_t value) {
    return i2cWriteReg(devAddr, regAddr, &value, 1);
}

bool i2cReadByte(uint8_t devAddr, uint8_t regAddr, uint8_t& value) {
    return i2cReadReg(devAddr, regAddr, &value, 1);
}

}  // namespace bsp
