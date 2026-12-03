#pragma once

#include "../ble/nav_types.h"
#include "../bsp/bsp_power.h"
#include "../bsp/bsp_imu.h"
#include "../bsp/bsp_rtc.h"

namespace motopod {

void uiInit();
void uiSetScreenMode(ScreenMode mode);
ScreenMode uiGetScreenMode();
uint8_t uiGetActivePageIndex();  // 1..4
void uiCyclePage();
void uiSetThemeMode(ThemeMode theme);
void uiShowToast(const char* text, uint32_t durationMs = 1800);
void uiShowShutdownOverlay();

void uiUpdate(
    bool bleConnected,
    const NavState& nav,
    const RoutePolyline& poly,
    const bsp::BatteryStatus& bat,
    const bsp::ImuTelemetry& imu,
    const bsp::DateTime& dt);

}  // namespace motopod
