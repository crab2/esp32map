#pragma once

#include <stdint.h>

namespace bsp {

struct ImuTelemetry {
    bool ready;
    float leanAngleDeg;     // Roll angle relative to zero reference (- = left, + = right)
    float pitchDeg;         // Pitch angle relative to zero reference
    float maxLeftLeanDeg;   // Session max left magnitude (>= 0)
    float maxRightLeanDeg;  // Session max right magnitude (>= 0)
    float accelG;           // Total acceleration magnitude (g)
};

bool imuInit();
void imuUpdate();
ImuTelemetry imuGetTelemetry();
void imuCalibrateZero();
void imuResetPeaks();

}  // namespace bsp
