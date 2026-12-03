#include "bsp_imu.h"
#include "bsp_i2c.h"
#include "bsp_pins.h"

#include <Arduino.h>
#include <Preferences.h>
#include <math.h>

namespace bsp {

// QMI8658A registers
constexpr uint8_t REG_WHO_AM_I   = 0x00;
constexpr uint8_t REG_CTRL1      = 0x02;
constexpr uint8_t REG_CTRL2      = 0x03;
constexpr uint8_t REG_CTRL3      = 0x04;
constexpr uint8_t REG_CTRL5      = 0x06;
constexpr uint8_t REG_CTRL6      = 0x07;
constexpr uint8_t REG_CTRL7      = 0x08;
constexpr uint8_t REG_AX_L       = 0x35;

constexpr float ACCEL_SCALE_4G   = 4.0f / 32768.0f;    // g / LSB
constexpr float GYRO_SCALE_256   = 256.0f / 32768.0f;  // deg/s / LSB

static uint8_t s_addr = ADDR_QMI8658;
static bool s_ready = false;
static float s_zeroRoll = 0.0f;
static float s_zeroPitch = 0.0f;
static float s_roll = 0.0f;
static float s_pitch = 0.0f;
static float s_maxLeft = 0.0f;
static float s_maxRight = 0.0f;
static float s_accelG = 1.0f;
static uint32_t s_lastUs = 0;

static void loadZeroFromNvs() {
    Preferences prefs;
    if (prefs.begin("motopod", true)) {
        s_zeroRoll = prefs.getFloat("imu_roll0", 0.0f);
        s_zeroPitch = prefs.getFloat("imu_pitch0", 0.0f);
        prefs.end();
    }
}

static void saveZeroToNvs() {
    Preferences prefs;
    if (prefs.begin("motopod", false)) {
        prefs.putFloat("imu_roll0", s_zeroRoll);
        prefs.putFloat("imu_pitch0", s_zeroPitch);
        prefs.end();
    }
}

bool imuInit() {
    loadZeroFromNvs();

    uint8_t who = 0;
    if (i2cReadByte(ADDR_QMI8658, REG_WHO_AM_I, who) && who == 0x05) {
        s_addr = ADDR_QMI8658;
    } else if (i2cReadByte(0x6A, REG_WHO_AM_I, who) && who == 0x05) {
        s_addr = 0x6A;
    } else {
        Serial.printf("[IMU] QMI8658 not detected (who=0x%02X)\n", who);
        s_ready = false;
        return false;
    }

    // Enable auto-increment, 2MHz osc
    i2cWriteByte(s_addr, REG_CTRL1, 0x60);
    // Accel: +-4G (0x10), 250Hz ODR (0x05) -> 0x15
    i2cWriteByte(s_addr, REG_CTRL2, 0x15);
    // Gyro: +-256 dps (0x40), 250Hz ODR (0x05) -> 0x45
    i2cWriteByte(s_addr, REG_CTRL3, 0x45);
    // Enable LPF on accel & gyro (moderate vibration filtering for motorcycles)
    i2cWriteByte(s_addr, REG_CTRL5, 0x55);
    // Disable AttitudeEngine motion on demand
    i2cWriteByte(s_addr, REG_CTRL6, 0x00);
    // Enable accel + gyro
    i2cWriteByte(s_addr, REG_CTRL7, 0x03);

    s_lastUs = micros();
    s_ready = true;
    Serial.printf("[IMU] QMI8658 ready at 0x%02X\n", s_addr);
    return true;
}

void imuUpdate() {
    if (!s_ready) return;

    uint8_t raw[12] = {0};
    if (!i2cReadReg(s_addr, REG_AX_L, raw, sizeof(raw))) return;

    auto readI16 = [&](int idx) -> int16_t {
        return static_cast<int16_t>((static_cast<uint16_t>(raw[idx + 1]) << 8) | raw[idx]);
    };

    const float ax = readI16(0) * ACCEL_SCALE_4G;
    const float ay = readI16(2) * ACCEL_SCALE_4G;
    const float az = readI16(4) * ACCEL_SCALE_4G;
    const float gx = readI16(6) * GYRO_SCALE_256;
    const float gy = readI16(8) * GYRO_SCALE_256;

    const uint32_t nowUs = micros();
    float dt = (nowUs - s_lastUs) * 1e-6f;
    s_lastUs = nowUs;
    if (dt <= 0.0f || dt > 0.25f) dt = 0.02f;

    s_accelG = sqrtf(ax * ax + ay * ay + az * az);

    // Mount orientation: screen vertical facing rider (USB bottom -Y, front +Z).
    // Compute roll around forward axis and pitch around lateral axis.
    const float accRoll  = atan2f(ax, sqrtf(ay * ay + az * az)) * 57.2957795f;
    const float accPitch = atan2f(az, sqrtf(ax * ax + ay * ay)) * 57.2957795f;

    // Complementary filter: high gyro weight dampens engine/road vibration
    constexpr float alpha = 0.94f;
    s_roll  = alpha * (s_roll + gy * dt) + (1.0f - alpha) * accRoll;
    s_pitch = alpha * (s_pitch + gx * dt) + (1.0f - alpha) * accPitch;

    const float relLean = s_roll - s_zeroRoll;
    if (relLean < -2.0f && (-relLean) > s_maxLeft && (-relLean) < 65.0f) {
        s_maxLeft = -relLean;
    } else if (relLean > 2.0f && relLean > s_maxRight && relLean < 65.0f) {
        s_maxRight = relLean;
    }
}

ImuTelemetry imuGetTelemetry() {
    ImuTelemetry t{};
    t.ready = s_ready;
    t.leanAngleDeg = s_roll - s_zeroRoll;
    t.pitchDeg = s_pitch - s_zeroPitch;
    t.maxLeftLeanDeg = s_maxLeft;
    t.maxRightLeanDeg = s_maxRight;
    t.accelG = s_accelG;
    return t;
}

void imuCalibrateZero() {
    s_zeroRoll = s_roll;
    s_zeroPitch = s_pitch;
    s_maxLeft = 0.0f;
    s_maxRight = 0.0f;
    saveZeroToNvs();
}

void imuResetPeaks() {
    s_maxLeft = 0.0f;
    s_maxRight = 0.0f;
}

}  // namespace bsp
