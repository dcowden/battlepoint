#pragma once

#include <stdint.h>

namespace target {

constexpr uint32_t kSignature = 0x1E942A;
void begin();
bool connect(uint32_t& signature);
bool disconnect();
bool programFlash(const uint8_t* image, uint16_t size);
bool programEeprom(const uint8_t* image, uint8_t size);

}  // namespace target
