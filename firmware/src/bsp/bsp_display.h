#pragma once

#include <stdint.h>

namespace bsp {

bool displayInit();
void displaySetBrightness(uint8_t percent);
uint8_t displayGetBrightness();
void displaySetDimmed(bool dimmed);
bool displayIsDimmed();
void displaySetRotation(uint8_t rot0to3);
uint8_t displayGetRotation();
void displayLvglTick();

}  // namespace bsp
