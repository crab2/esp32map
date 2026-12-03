#pragma once

#include "nav_types.h"
#include "../bsp/bsp_power.h"
#include "../bsp/bsp_imu.h"

namespace motopod {

void bleInit();
bool bleIsConnected();
bool bleCopyNavState(NavState& out);
bool bleCopyRoutePolyline(RoutePolyline& out);
bool blePopControlEvent(ControlEvent& out);

void bleNotifyTelemetry(
    const bsp::BatteryStatus& bat,
    const bsp::ImuTelemetry& imu,
    uint8_t activePage,
    uint8_t brightness,
    bool chimeEnabled,
    bool rtcReady);

void bleNotifyButtonEvent(uint8_t eventCode);

}  // namespace motopod
