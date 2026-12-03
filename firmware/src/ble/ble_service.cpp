#include "ble_service.h"
#include "../bsp/bsp_pins.h"

#include <Arduino.h>
#include <NimBLEDevice.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <string.h>

namespace motopod {

static SemaphoreHandle_t s_stateMutex = nullptr;
static NavState s_navState{};
static RoutePolyline s_polyline{};
static ControlEvent s_pendingCtrl{};
static bool s_navDirty = false;
static bool s_polyDirty = false;
static bool s_ctrlDirty = false;
static volatile bool s_connected = false;

static NimBLECharacteristic* s_telemetryChar = nullptr;
static NimBLECharacteristic* s_buttonChar = nullptr;

static uint16_t readU16LE(const uint8_t* p) {
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

static uint32_t readU32LE(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

static void writeU16LE(uint8_t* p, uint16_t v) {
    p[0] = static_cast<uint8_t>(v & 0xFF);
    p[1] = static_cast<uint8_t>((v >> 8) & 0xFF);
}

class ServerCallbacks : public NimBLEServerCallbacks {
    void onConnect(NimBLEServer* server) override {
        s_connected = true;
        Serial.println("[BLE] iPhone connected");
    }

    void onDisconnect(NimBLEServer* server) override {
        s_connected = false;
        Serial.println("[BLE] iPhone disconnected, restarting advertising");
        NimBLEDevice::startAdvertising();
    }
};

class NavStateCallbacks : public NimBLECharacteristicCallbacks {
    void onWrite(NimBLECharacteristic* chr) override {
        std::string val = chr->getValue();
        const uint8_t* d = reinterpret_cast<const uint8_t*>(val.data());
        const size_t len = val.size();
        if (len < 28 || d[0] != PROTOCOL_VERSION) return;

        NavState parsed{};
        parsed.status           = static_cast<NavStatus>(d[1]);
        parsed.maneuver         = static_cast<ManeuverIcon>(d[2]);
        parsed.nextManeuver     = static_cast<ManeuverIcon>(d[3]);
        parsed.stepRemainDistM  = readU32LE(d + 4);
        parsed.routeRemainDistM = readU32LE(d + 8);
        parsed.routeRemainTimeS = readU32LE(d + 12);
        parsed.speedKmh10       = readU16LE(d + 16);
        parsed.speedLimitKmh    = d[18];
        parsed.cameraType       = d[19];
        parsed.cameraDistM      = readU16LE(d + 20);
        parsed.progressPct      = d[22] > 100 ? 100 : d[22];
        parsed.headingDeg       = readU16LE(d + 23) % 360;
        parsed.phoneBatteryPct  = d[25];
        parsed.flags            = d[26];

        size_t pos = 27;
        uint8_t nextLen = d[pos++];
        if (pos + nextLen <= len) {
            size_t copyLen = nextLen < (sizeof(parsed.nextRoadName) - 1) ? nextLen : (sizeof(parsed.nextRoadName) - 1);
            memcpy(parsed.nextRoadName, d + pos, copyLen);
            parsed.nextRoadName[copyLen] = '\0';
            pos += nextLen;
        }

        if (pos < len) {
            uint8_t currLen = d[pos++];
            if (pos + currLen <= len) {
                size_t copyLen = currLen < (sizeof(parsed.currRoadName) - 1) ? currLen : (sizeof(parsed.currRoadName) - 1);
                memcpy(parsed.currRoadName, d + pos, copyLen);
                parsed.currRoadName[copyLen] = '\0';
                pos += currLen;
            }
        }

        if (pos < len) {
            uint8_t lc = d[pos++];
            if (lc > 8) lc = 8;
            if (pos + lc <= len) {
                parsed.laneCount = lc;
                memcpy(parsed.lanes, d + pos, lc);
            }
        }

        parsed.lastUpdateMs = millis();

        if (xSemaphoreTake(s_stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
            s_navState = parsed;
            s_navDirty = true;
            xSemaphoreGive(s_stateMutex);
        }
    }
};

class PolylineCallbacks : public NimBLECharacteristicCallbacks {
    void onWrite(NimBLECharacteristic* chr) override {
        std::string val = chr->getValue();
        const uint8_t* d = reinterpret_cast<const uint8_t*>(val.data());
        const size_t len = val.size();
        if (len < 6 || d[0] != PROTOCOL_VERSION) return;

        RoutePolyline poly{};
        poly.seq          = d[1];
        poly.scaleMeters  = readU16LE(d + 2);
        if (poly.scaleMeters < 50) poly.scaleMeters = 200;
        uint8_t count     = d[4];
        if (count > 64) count = 64;
        poly.turnPointIdx = d[5];

        if (len < static_cast<size_t>(6 + count * 2)) return;
        poly.pointCount = count;
        for (uint8_t i = 0; i < count; ++i) {
            poly.points[i].dx = static_cast<int8_t>(d[6 + i * 2]);
            poly.points[i].dy = static_cast<int8_t>(d[6 + i * 2 + 1]);
        }
        poly.lastUpdateMs = millis();

        if (xSemaphoreTake(s_stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
            s_polyline = poly;
            s_polyDirty = true;
            xSemaphoreGive(s_stateMutex);
        }
    }
};

class ControlCallbacks : public NimBLECharacteristicCallbacks {
    void onWrite(NimBLECharacteristic* chr) override {
        std::string val = chr->getValue();
        const uint8_t* d = reinterpret_cast<const uint8_t*>(val.data());
        const size_t len = val.size();
        if (len < 1) return;

        if (xSemaphoreTake(s_stateMutex, pdMS_TO_TICKS(50)) != pdTRUE) return;

        const uint8_t cmd = d[0];
        switch (cmd) {
            case 0x01:  // Sync RTC time
                if (len >= 9) {
                    s_pendingCtrl.hasTimeSync = true;
                    s_pendingCtrl.year    = readU16LE(d + 1);
                    s_pendingCtrl.month   = d[3];
                    s_pendingCtrl.day     = d[4];
                    s_pendingCtrl.weekday = d[5];
                    s_pendingCtrl.hour    = d[6];
                    s_pendingCtrl.minute  = d[7];
                    s_pendingCtrl.second  = d[8];
                    s_ctrlDirty = true;
                }
                break;
            case 0x02:  // Brightness
                if (len >= 2) {
                    s_pendingCtrl.hasBrightness = true;
                    s_pendingCtrl.brightness = d[1];
                    s_ctrlDirty = true;
                }
                break;
            case 0x03:  // Screen mode
                if (len >= 2 && d[1] <= 4) {
                    s_pendingCtrl.hasScreenMode = true;
                    s_pendingCtrl.screenMode = static_cast<ScreenMode>(d[1]);
                    s_ctrlDirty = true;
                }
                break;
            case 0x04:  // Theme
                if (len >= 2 && d[1] <= 2) {
                    s_pendingCtrl.hasTheme = true;
                    s_pendingCtrl.theme = static_cast<ThemeMode>(d[1]);
                    s_ctrlDirty = true;
                }
                break;
            case 0x05:  // Audio chime config / test
                if (len >= 4) {
                    s_pendingCtrl.hasAudio = true;
                    s_pendingCtrl.audioEnabled = (d[1] != 0);
                    s_pendingCtrl.audioVolume = d[2];
                    s_pendingCtrl.testTone = d[3];
                    s_ctrlDirty = true;
                }
                break;
            case 0x06:  // Calibrate IMU zero
                s_pendingCtrl.calibrateImu = true;
                s_ctrlDirty = true;
                break;
            case 0x07:  // Display rotation
                if (len >= 2) {
                    s_pendingCtrl.hasRotation = true;
                    s_pendingCtrl.rotation = d[1] & 0x03;
                    s_ctrlDirty = true;
                }
                break;
            default:
                break;
        }
        xSemaphoreGive(s_stateMutex);
    }
};

static ServerCallbacks s_serverCbs;
static NavStateCallbacks s_navCbs;
static PolylineCallbacks s_polyCbs;
static ControlCallbacks s_ctrlCbs;

void bleInit() {
    s_stateMutex = xSemaphoreCreateMutex();

    NimBLEDevice::init(BLE_DEVICE_NAME);
    NimBLEDevice::setMTU(512);
    NimBLEDevice::setPower(ESP_PWR_LVL_P9);

    NimBLEServer* server = NimBLEDevice::createServer();
    server->setCallbacks(&s_serverCbs);

    NimBLEService* service = server->createService(UUID_SERVICE);

    auto* navChar = service->createCharacteristic(
        UUID_CHAR_NAV_STATE,
        NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
    navChar->setCallbacks(&s_navCbs);

    auto* polyChar = service->createCharacteristic(
        UUID_CHAR_ROUTE_POLYLINE,
        NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
    polyChar->setCallbacks(&s_polyCbs);

    auto* ctrlChar = service->createCharacteristic(
        UUID_CHAR_CONTROL,
        NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
    ctrlChar->setCallbacks(&s_ctrlCbs);

    s_telemetryChar = service->createCharacteristic(
        UUID_CHAR_TELEMETRY,
        NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY);

    s_buttonChar = service->createCharacteristic(
        UUID_CHAR_BUTTON_EVENT,
        NIMBLE_PROPERTY::NOTIFY);

    service->start();

    NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
    adv->addServiceUUID(UUID_SERVICE);
    adv->setScanResponse(true);
    adv->setMinPreferred(0x06);  // Fast iOS connection interval (~7.5ms)
    adv->setMaxPreferred(0x18);
    adv->start();

    Serial.println("[BLE] Advertising as MotoPod-185");
}

bool bleIsConnected() {
    return s_connected;
}

bool bleCopyNavState(NavState& out) {
    bool dirty = false;
    if (xSemaphoreTake(s_stateMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        out = s_navState;
        dirty = s_navDirty;
        s_navDirty = false;
        xSemaphoreGive(s_stateMutex);
    }
    return dirty;
}

bool bleCopyRoutePolyline(RoutePolyline& out) {
    bool dirty = false;
    if (xSemaphoreTake(s_stateMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        out = s_polyline;
        dirty = s_polyDirty;
        s_polyDirty = false;
        xSemaphoreGive(s_stateMutex);
    }
    return dirty;
}

bool blePopControlEvent(ControlEvent& out) {
    bool has = false;
    if (xSemaphoreTake(s_stateMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        if (s_ctrlDirty) {
            out = s_pendingCtrl;
            s_pendingCtrl = ControlEvent{};
            s_ctrlDirty = false;
            has = true;
        }
        xSemaphoreGive(s_stateMutex);
    }
    return has;
}

void bleNotifyTelemetry(
    const bsp::BatteryStatus& bat,
    const bsp::ImuTelemetry& imu,
    uint8_t activePage,
    uint8_t brightness,
    bool chimeEnabled,
    bool rtcReady)
{
    if (!s_telemetryChar) return;

    uint8_t pkt[17] = {0};
    pkt[0] = PROTOCOL_VERSION;
    writeU16LE(pkt + 1, bat.millivolts);
    pkt[3] = bat.percent;
    pkt[4] = activePage;
    pkt[5] = brightness;
    writeU16LE(pkt + 6, static_cast<uint16_t>(static_cast<int16_t>(imu.leanAngleDeg * 10.0f)));
    writeU16LE(pkt + 8, static_cast<uint16_t>(imu.maxLeftLeanDeg * 10.0f));
    writeU16LE(pkt + 10, static_cast<uint16_t>(imu.maxRightLeanDeg * 10.0f));
    writeU16LE(pkt + 12, static_cast<uint16_t>(static_cast<int16_t>(imu.pitchDeg * 10.0f)));
    uint8_t flags = 0;
    if (chimeEnabled) flags |= (1U << 0);
    if (bat.usbPowered) flags |= (1U << 1);
    if (imu.ready) flags |= (1U << 2);
    if (rtcReady) flags |= (1U << 3);
    pkt[14] = flags;
    pkt[15] = FW_VERSION_MAJOR;
    pkt[16] = FW_VERSION_MINOR;

    s_telemetryChar->setValue(pkt, sizeof(pkt));
    if (s_connected) {
        s_telemetryChar->notify();
    }
}

void bleNotifyButtonEvent(uint8_t eventCode) {
    if (!s_buttonChar || !s_connected) return;
    s_buttonChar->setValue(&eventCode, 1);
    s_buttonChar->notify();
}

}  // namespace motopod
