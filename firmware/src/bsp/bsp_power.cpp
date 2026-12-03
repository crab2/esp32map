#include "bsp_power.h"
#include "bsp_pins.h"
#include <Arduino.h>

namespace bsp {

constexpr float BAT_DIVIDER_RATIO   = 3.0f;
constexpr float BAT_CALIB_OFFSET    = 0.990476f;
constexpr uint32_t DEBOUNCE_MS      = 35;
constexpr uint32_t DOUBLE_CLICK_MS  = 350;
constexpr uint32_t BOOT_LONG_MS     = 1200;
constexpr uint32_t PWR_SHUTDOWN_MS  = 2500;

static float s_emaVolts = 0.0f;

// PWR key state
static bool s_pwrWaitReleaseOnBoot = false;
static bool s_pwrPressed = false;
static uint32_t s_pwrDownMs = 0;
static bool s_pwrShutdownTriggered = false;

// BOOT key state
static bool s_bootPressed = false;
static uint32_t s_bootDownMs = 0;
static bool s_bootLongFired = false;
static uint8_t s_bootClickCount = 0;
static uint32_t s_bootLastUpMs = 0;

void powerLatchHold() {
    pinMode(PIN_PWR_LATCH, OUTPUT);
    digitalWrite(PIN_PWR_LATCH, HIGH);
}

void powerInit() {
    pinMode(PIN_PWR_KEY_IN, INPUT);
    pinMode(PIN_BOOT_KEY, INPUT_PULLUP);
    // Immediately latch battery power so releasing the PWR button does not cut power.
    powerLatchHold();

    // If user is still holding PWR from power-on, ignore until released once.
    if (digitalRead(PIN_PWR_KEY_IN) == LOW) {
        s_pwrWaitReleaseOnBoot = true;
    }

    analogReadResolution(12);
    analogSetPinAttenuation(PIN_BAT_ADC, ADC_11db);

    // Seed battery EMA
    uint32_t sumMv = 0;
    for (int i = 0; i < 8; ++i) {
        sumMv += analogReadMilliVolts(PIN_BAT_ADC);
        delay(2);
    }
    s_emaVolts = ((sumMv / 8.0f) * BAT_DIVIDER_RATIO / 1000.0f) / BAT_CALIB_OFFSET;
}

void powerShutdown() {
    digitalWrite(PIN_PWR_LATCH, LOW);
    // If USB-powered, cutting latch won't turn off board; enter deep sleep until button press.
    delay(300);
    esp_deep_sleep_start();
}

static uint8_t lipoVoltageToPercent(float v) {
    // 1S LiPo resting/light-load lookup table (3.30V = 0% .. 4.18V = 100%)
    static constexpr float kVolts[] = {3.30f, 3.50f, 3.62f, 3.70f, 3.76f, 3.82f, 3.89f, 3.97f, 4.06f, 4.14f, 4.18f};
    static constexpr uint8_t kPct[] = {    0,    10,    20,    30,    40,    50,    60,    70,    80,    90,   100};
    if (v <= kVolts[0]) return 0;
    if (v >= kVolts[10]) return 100;
    for (int i = 0; i < 10; ++i) {
        if (v >= kVolts[i] && v <= kVolts[i + 1]) {
            float t = (v - kVolts[i]) / (kVolts[i + 1] - kVolts[i]);
            return static_cast<uint8_t>(kPct[i] + t * (kPct[i + 1] - kPct[i]) + 0.5f);
        }
    }
    return 100;
}

BatteryStatus powerReadBattery() {
    uint32_t sumMv = 0;
    for (int i = 0; i < 4; ++i) {
        sumMv += analogReadMilliVolts(PIN_BAT_ADC);
    }
    float volts = ((sumMv / 4.0f) * BAT_DIVIDER_RATIO / 1000.0f) / BAT_CALIB_OFFSET;
    if (s_emaVolts < 0.5f) {
        s_emaVolts = volts;
    } else {
        s_emaVolts = s_emaVolts * 0.85f + volts * 0.15f;
    }

    BatteryStatus st{};
    st.millivolts = static_cast<uint16_t>(s_emaVolts * 1000.0f + 0.5f);
    st.percent = lipoVoltageToPercent(s_emaVolts);
    st.usbPowered = (s_emaVolts > 4.24f);
    return st;
}

ButtonAction powerPollButtons() {
    const uint32_t now = millis();

    // --- PWR Button (GPIO 6, active LOW) ---
    const bool pwrLow = (digitalRead(PIN_PWR_KEY_IN) == LOW);
    if (s_pwrWaitReleaseOnBoot) {
        if (!pwrLow) {
            s_pwrWaitReleaseOnBoot = false;
        }
    } else {
        if (pwrLow && !s_pwrPressed) {
            s_pwrPressed = true;
            s_pwrDownMs = now;
            s_pwrShutdownTriggered = false;
        } else if (pwrLow && s_pwrPressed) {
            if (!s_pwrShutdownTriggered && (now - s_pwrDownMs) >= PWR_SHUTDOWN_MS) {
                s_pwrShutdownTriggered = true;
                return ButtonAction::PwrShutdown;
            }
        } else if (!pwrLow && s_pwrPressed) {
            s_pwrPressed = false;
            const uint32_t held = now - s_pwrDownMs;
            if (!s_pwrShutdownTriggered && held >= DEBOUNCE_MS && held < PWR_SHUTDOWN_MS) {
                return ButtonAction::PwrShort;
            }
        }
    }

    // --- BOOT Button (GPIO 0, active LOW) ---
    const bool bootLow = (digitalRead(PIN_BOOT_KEY) == LOW);
    if (bootLow && !s_bootPressed) {
        s_bootPressed = true;
        s_bootDownMs = now;
        s_bootLongFired = false;
    } else if (bootLow && s_bootPressed) {
        if (!s_bootLongFired && (now - s_bootDownMs) >= BOOT_LONG_MS) {
            s_bootLongFired = true;
            s_bootClickCount = 0;
            return ButtonAction::BootLong;
        }
    } else if (!bootLow && s_bootPressed) {
        s_bootPressed = false;
        const uint32_t held = now - s_bootDownMs;
        if (!s_bootLongFired && held >= DEBOUNCE_MS) {
            s_bootClickCount++;
            s_bootLastUpMs = now;
            if (s_bootClickCount >= 2) {
                s_bootClickCount = 0;
                return ButtonAction::BootDouble;
            }
        }
    }

    if (s_bootClickCount == 1 && !s_bootPressed && (now - s_bootLastUpMs) > DOUBLE_CLICK_MS) {
        s_bootClickCount = 0;
        return ButtonAction::BootShort;
    }

    return ButtonAction::None;
}

}  // namespace bsp
