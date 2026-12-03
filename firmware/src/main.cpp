#include <Arduino.h>
#include <Preferences.h>

#include "bsp/bsp_pins.h"
#include "bsp/bsp_i2c.h"
#include "bsp/bsp_tca9554.h"
#include "bsp/bsp_power.h"
#include "bsp/bsp_display.h"
#include "bsp/bsp_imu.h"
#include "bsp/bsp_rtc.h"
#include "bsp/bsp_audio.h"
#include "ble/ble_service.h"
#include "ui/ui_manager.h"

namespace {

motopod::NavState       g_nav{};
motopod::RoutePolyline  g_poly{};
bsp::BatteryStatus      g_bat{3900, 80, false};
bsp::ImuTelemetry       g_imu{};
bsp::DateTime           g_dt{};

uint32_t g_lastImuMs       = 0;
uint32_t g_lastSensorMs    = 0;
uint32_t g_lastUiMs        = 0;
uint32_t g_lastTelemetryMs = 0;
bool     g_wasBleConnected = false;

void loadPersistedPrefs() {
    Preferences prefs;
    if (prefs.begin("motopod", true)) {
        uint8_t br = prefs.getUChar("brightness", 80);
        uint8_t rot = prefs.getUChar("rotation", 0);
        bool chime = prefs.getBool("chime", true);
        uint8_t vol = prefs.getUChar("volume", 65);
        prefs.end();

        bsp::displaySetBrightness(br);
        bsp::displaySetRotation(rot);
        bsp::audioSetEnabled(chime);
        bsp::audioSetVolume(vol);
    }
}

void savePrefUChar(const char* key, uint8_t value) {
    Preferences prefs;
    if (prefs.begin("motopod", false)) {
        prefs.putUChar(key, value);
        prefs.end();
    }
}

void savePrefBool(const char* key, bool value) {
    Preferences prefs;
    if (prefs.begin("motopod", false)) {
        prefs.putBool(key, value);
        prefs.end();
    }
}

void handleControlEvent(const motopod::ControlEvent& ev) {
    if (ev.hasTimeSync) {
        bsp::DateTime dt{ev.year, ev.month, ev.day, ev.weekday, ev.hour, ev.minute, ev.second, true};
        bsp::rtcSet(dt);
        g_dt = dt;
    }
    if (ev.hasBrightness) {
        bsp::displaySetDimmed(false);
        bsp::displaySetBrightness(ev.brightness);
        savePrefUChar("brightness", bsp::displayGetBrightness());
    }
    if (ev.hasScreenMode) {
        motopod::uiSetScreenMode(ev.screenMode);
    }
    if (ev.hasTheme) {
        motopod::uiSetThemeMode(ev.theme);
    }
    if (ev.hasAudio) {
        bsp::audioSetEnabled(ev.audioEnabled);
        bsp::audioSetVolume(ev.audioVolume);
        savePrefBool("chime", ev.audioEnabled);
        savePrefUChar("volume", ev.audioVolume);
        if (ev.testTone >= 1 && ev.testTone <= 3) {
            bsp::audioPlayChime(static_cast<bsp::ChimeType>(ev.testTone));
        }
    }
    if (ev.calibrateImu) {
        bsp::imuCalibrateZero();
        motopod::uiShowToast("倾角已归零", 1500);
    }
    if (ev.hasRotation) {
        bsp::displaySetRotation(ev.rotation);
        savePrefUChar("rotation", ev.rotation);
        motopod::uiShowToast("屏幕已旋转", 1200);
    }
}

void handleButtonAction(bsp::ButtonAction act) {
    if (act == bsp::ButtonAction::None) return;

    // Wake dimmed display on any button press
    if (bsp::displayIsDimmed() && act != bsp::ButtonAction::PwrShutdown) {
        bsp::displaySetDimmed(false);
        return;
    }

    switch (act) {
        case bsp::ButtonAction::BootShort:
            motopod::uiCyclePage();
            motopod::bleNotifyButtonEvent(1);
            break;

        case bsp::ButtonAction::BootDouble: {
            uint8_t cur = bsp::displayGetBrightness();
            uint8_t next = (cur < 50) ? 70 : (cur < 90 ? 100 : 35);
            bsp::displaySetBrightness(next);
            savePrefUChar("brightness", next);
            char msg[32];
            snprintf(msg, sizeof(msg), "亮度 %u%%", next);
            motopod::uiShowToast(msg, 1200);
            motopod::bleNotifyButtonEvent(2);
            break;
        }

        case bsp::ButtonAction::BootLong:
            bsp::imuCalibrateZero();
            motopod::uiShowToast("倾角已归零", 1500);
            motopod::bleNotifyButtonEvent(3);
            break;

        case bsp::ButtonAction::PwrShort:
            bsp::displaySetDimmed(!bsp::displayIsDimmed());
            motopod::bleNotifyButtonEvent(4);
            break;

        case bsp::ButtonAction::PwrShutdown:
            motopod::uiShowShutdownOverlay();
            delay(450);
            bsp::displaySetDimmed(true);
            bsp::powerShutdown();
            break;

        default:
            break;
    }
}

}  // namespace

void setup() {
    // 1. Latch battery power FIRST so releasing PWR button stays powered on
    bsp::powerInit();

    Serial.begin(115200);
    delay(80);
    Serial.println("\n=== MotoPod-185 Firmware Starting ===");

    // 2. Shared I2C + IO Expander (must precede ST77916 reset on EXIO2)
    bsp::i2cInit();
    bsp::exioInit();

    // 3. Peripherals
    bsp::rtcInit();
    bsp::imuInit();
    bsp::audioInit();

    // 4. Display & LVGL UI
    if (!bsp::displayInit()) {
        Serial.println("[FATAL] Display init failed!");
    }
    loadPersistedPrefs();
    motopod::uiInit();

    // 5. BLE GATT server
    motopod::bleInit();

    // Prime initial sensor readings
    g_bat = bsp::powerReadBattery();
    bsp::rtcRead(g_dt);
    g_imu = bsp::imuGetTelemetry();

    Serial.println("[SYS] MotoPod-185 ready");
}

void loop() {
    const uint32_t now = millis();

    // 1. LVGL pump (~200 Hz responsiveness)
    bsp::displayLvglTick();

    // 2. Physical buttons (PWR + BOOT)
    handleButtonAction(bsp::powerPollButtons());

    // 3. BLE connection chime & state reset
    const bool bleConn = motopod::bleIsConnected();
    if (bleConn && !g_wasBleConnected) {
        bsp::audioPlayChime(bsp::ChimeType::Connected);
        motopod::uiShowToast("蓝牙已连接", 1400);
    } else if (!bleConn && g_wasBleConnected) {
        g_nav.status = motopod::NavStatus::Idle;
        motopod::uiShowToast("蓝牙已断开", 1600);
    }
    g_wasBleConnected = bleConn;

    // 4. Incoming BLE frames
    motopod::NavState incomingNav;
    if (motopod::bleCopyNavState(incomingNav)) {
        const bool triggerChime = (incomingNav.flags & motopod::FLAG_CHIME_TRIGGER) != 0;
        const bool justArrived = (incomingNav.status == motopod::NavStatus::Arrived &&
                                  g_nav.status != motopod::NavStatus::Arrived);
        g_nav = incomingNav;
        if (justArrived) {
            bsp::audioPlayChime(bsp::ChimeType::Arrived);
        } else if (triggerChime) {
            if (g_nav.cameraType != 0 && g_nav.cameraDistM > 0 && g_nav.cameraDistM <= 400) {
                bsp::audioPlayChime(bsp::ChimeType::CameraAlert);
            } else {
                bsp::audioPlayChime(bsp::ChimeType::TurnDing);
            }
        }
    }

    motopod::bleCopyRoutePolyline(g_poly);

    motopod::ControlEvent ctrl;
    if (motopod::blePopControlEvent(ctrl)) {
        handleControlEvent(ctrl);
    }

    // 5. IMU sensor fusion at 50 Hz
    if (now - g_lastImuMs >= 20) {
        g_lastImuMs = now;
        bsp::imuUpdate();
        g_imu = bsp::imuGetTelemetry();
    }

    // 6. Battery & RTC polling at 1 Hz
    if (now - g_lastSensorMs >= 1000) {
        g_lastSensorMs = now;
        g_bat = bsp::powerReadBattery();
        bsp::rtcRead(g_dt);
    }

    // 7. UI refresh at 15 Hz (smooth lean gauge & scrolling text, low power)
    if (now - g_lastUiMs >= 66) {
        g_lastUiMs = now;
        motopod::uiUpdate(bleConn, g_nav, g_poly, g_bat, g_imu, g_dt);
    }

    // 8. BLE telemetry push to iPhone at 2 Hz
    if (now - g_lastTelemetryMs >= 500) {
        g_lastTelemetryMs = now;
        motopod::bleNotifyTelemetry(
            g_bat,
            g_imu,
            motopod::uiGetActivePageIndex(),
            bsp::displayGetBrightness(),
            bsp::audioIsEnabled(),
            bsp::rtcIsReady());
    }

    delay(4);
}
