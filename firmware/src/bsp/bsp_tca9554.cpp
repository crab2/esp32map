#include "bsp_tca9554.h"
#include "bsp_i2c.h"
#include "bsp_pins.h"

namespace bsp {

constexpr uint8_t REG_INPUT  = 0x00;
constexpr uint8_t REG_OUTPUT = 0x01;
constexpr uint8_t REG_POL    = 0x02;
constexpr uint8_t REG_CONFIG = 0x03;

static uint8_t s_outputShadow = 0xFF;

bool exioInit() {
    // Configure EXIO4 & EXIO5 (IMU interrupts) as inputs, others as outputs.
    // Bit 0 = EXIO1 ... Bit 7 = EXIO8 (0 = output, 1 = input)
    const uint8_t dirMask = (1U << (EXIO_IMU_INT2 - 1)) | (1U << (EXIO_IMU_INT1 - 1));
    if (!i2cWriteByte(ADDR_TCA9554, REG_POL, 0x00)) return false;
    if (!i2cWriteByte(ADDR_TCA9554, REG_OUTPUT, s_outputShadow)) return false;
    if (!i2cWriteByte(ADDR_TCA9554, REG_CONFIG, dirMask)) return false;
    return true;
}

bool exioSetPin(uint8_t pin1to8, bool high) {
    if (pin1to8 < 1 || pin1to8 > 8) return false;
    uint8_t cur = s_outputShadow;
    i2cReadByte(ADDR_TCA9554, REG_OUTPUT, cur);
    const uint8_t bit = static_cast<uint8_t>(1U << (pin1to8 - 1));
    if (high) {
        cur |= bit;
    } else {
        cur &= static_cast<uint8_t>(~bit);
    }
    s_outputShadow = cur;
    return i2cWriteByte(ADDR_TCA9554, REG_OUTPUT, cur);
}

bool exioReadPin(uint8_t pin1to8, bool& high) {
    if (pin1to8 < 1 || pin1to8 > 8) return false;
    uint8_t val = 0;
    if (!i2cReadByte(ADDR_TCA9554, REG_INPUT, val)) return false;
    high = ((val >> (pin1to8 - 1)) & 0x01U) != 0;
    return true;
}

}  // namespace bsp
