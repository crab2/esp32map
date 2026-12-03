#pragma once

#include <stdint.h>
#include <stddef.h>

namespace motopod {

// Custom MotoPod-185 128-bit BLE GATT UUIDs (must match iOS MotoPodProtocol.swift)
constexpr const char* BLE_DEVICE_NAME          = "MotoPod-185";
constexpr const char* UUID_SERVICE             = "8D740001-9A2B-4E1C-B6D0-185000000001";
constexpr const char* UUID_CHAR_NAV_STATE      = "8D740002-9A2B-4E1C-B6D0-185000000001";
constexpr const char* UUID_CHAR_ROUTE_POLYLINE = "8D740003-9A2B-4E1C-B6D0-185000000001";
constexpr const char* UUID_CHAR_CONTROL        = "8D740004-9A2B-4E1C-B6D0-185000000001";
constexpr const char* UUID_CHAR_TELEMETRY      = "8D740005-9A2B-4E1C-B6D0-185000000001";
constexpr const char* UUID_CHAR_BUTTON_EVENT   = "8D740006-9A2B-4E1C-B6D0-185000000001";

constexpr uint8_t PROTOCOL_VERSION = 0x01;

enum class NavStatus : uint8_t {
    Idle       = 0,
    Navigating = 1,
    Simulating = 2,
    Rerouting  = 3,
    Arrived    = 4,
    GpsWeak    = 5,
};

enum class ManeuverIcon : uint8_t {
    None            = 0,
    Straight        = 1,
    TurnLeft        = 2,
    TurnRight       = 3,
    SlightLeft      = 4,
    SlightRight     = 5,
    SharpLeft       = 6,
    SharpRight      = 7,
    UTurnLeft       = 8,
    UTurnRight      = 9,
    RoundaboutEnter = 10,
    RoundaboutExit  = 11,
    MergeLeft       = 12,
    MergeRight      = 13,
    Tunnel          = 14,
    TollGate        = 15,
    ServiceArea     = 16,
    Waypoint        = 17,
    Destination     = 18,
};

enum class ScreenMode : uint8_t {
    AutoHud   = 0,  // Automatically switches between Clock (idle) and HUD (navigating)
    Hud       = 1,  // Turn-by-turn big arrow HUD
    RadarMap  = 2,  // Heading-up vector mini-map radar
    Telemetry = 3,  // Speedometer + QMI8658 lean angle horizon
    Clock     = 4,  // Standby watch face + BLE pairing status
};

enum class ThemeMode : uint8_t {
    Auto = 0,
    Dark = 1,
    Day  = 2,
};

constexpr uint8_t FLAG_NIGHT_MODE    = (1U << 0);
constexpr uint8_t FLAG_CHIME_TRIGGER = (1U << 1);
constexpr uint8_t FLAG_OVER_SPEED    = (1U << 2);
constexpr uint8_t FLAG_TRAFFIC_JAM   = (1U << 3);
constexpr uint8_t FLAG_AMAP_SOURCE   = (1U << 4);

struct NavState {
    NavStatus status = NavStatus::Idle;
    ManeuverIcon maneuver = ManeuverIcon::None;
    ManeuverIcon nextManeuver = ManeuverIcon::None;
    uint32_t stepRemainDistM = 0;
    uint32_t routeRemainDistM = 0;
    uint32_t routeRemainTimeS = 0;
    uint16_t speedKmh10 = 0;
    uint8_t speedLimitKmh = 0;
    uint8_t cameraType = 0;
    uint16_t cameraDistM = 0;
    uint8_t progressPct = 0;
    uint16_t headingDeg = 0;
    uint8_t phoneBatteryPct = 255;
    uint8_t flags = 0;
    char nextRoadName[68] = {0};
    char currRoadName[52] = {0};
    uint8_t laneCount = 0;
    uint8_t lanes[8] = {0};
    uint32_t lastUpdateMs = 0;
};

struct PolyPoint {
    int8_t dx;  // -120..+120 (+right)
    int8_t dy;  // -120..+120 (+forward)
};

struct RoutePolyline {
    uint8_t seq = 0;
    uint16_t scaleMeters = 300;
    uint8_t pointCount = 0;
    uint8_t turnPointIdx = 255;
    PolyPoint points[64] = {};
    uint32_t lastUpdateMs = 0;
};

struct ControlEvent {
    bool hasTimeSync = false;
    uint16_t year = 2026;
    uint8_t month = 1, day = 1, weekday = 0, hour = 0, minute = 0, second = 0;

    bool hasBrightness = false;
    uint8_t brightness = 80;

    bool hasScreenMode = false;
    ScreenMode screenMode = ScreenMode::AutoHud;

    bool hasTheme = false;
    ThemeMode theme = ThemeMode::Auto;

    bool hasAudio = false;
    bool audioEnabled = true;
    uint8_t audioVolume = 65;
    uint8_t testTone = 0;

    bool calibrateImu = false;

    bool hasRotation = false;
    uint8_t rotation = 0;
};

}  // namespace motopod
