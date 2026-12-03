#pragma once

#include <stdint.h>

namespace bsp {

bool exioInit();
bool exioSetPin(uint8_t pin1to8, bool high);
bool exioReadPin(uint8_t pin1to8, bool& high);

}  // namespace bsp
