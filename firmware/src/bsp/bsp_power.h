#pragma once

#include <stdint.h>

namespace bsp {

enum class ButtonAction : uint8_t {
    None        = 0,
    BootShort   = 1,  // Cycle display page
    BootDouble  = 2,  // Cycle brightness preset
    BootLong    = 3,  // Calibrate IMU zero lean angle
    PwrShort    = 4,  // Dim / wake screen
    PwrShutdown = 5,  // Long press >= 2.5s power off
};

struct BatteryStatus {
    uint16_t millivolts;
    uint8_t percent;
    bool usbPowered;
};

void powerInit();
void powerLatchHold();
void powerShutdown();
ButtonAction powerPollButtons();
BatteryStatus powerReadBattery();

}  // namespace bsp
