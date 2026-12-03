#pragma once

#include <stdint.h>
#include <stddef.h>

namespace bsp {

bool i2cInit();
bool i2cWriteReg(uint8_t devAddr, uint8_t regAddr, const uint8_t* data, size_t len);
bool i2cReadReg(uint8_t devAddr, uint8_t regAddr, uint8_t* data, size_t len);
bool i2cWriteByte(uint8_t devAddr, uint8_t regAddr, uint8_t value);
bool i2cReadByte(uint8_t devAddr, uint8_t regAddr, uint8_t& value);
bool i2cProbe(uint8_t devAddr);

}  // namespace bsp
