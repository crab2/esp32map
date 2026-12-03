#pragma once

#include <stdint.h>

namespace bsp {

struct DateTime {
    uint16_t year;
    uint8_t month;
    uint8_t day;
    uint8_t weekday;  // 0=Sun..6=Sat
    uint8_t hour;
    uint8_t minute;
    uint8_t second;
    bool valid;
};

bool rtcInit();
bool rtcRead(DateTime& out);
bool rtcSet(const DateTime& dt);
bool rtcIsReady();

}  // namespace bsp
