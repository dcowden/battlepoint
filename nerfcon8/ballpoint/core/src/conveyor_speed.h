#pragma once

#include <stdint.h>

namespace ballpoint {

// ADC endpoints may be measured on the assembled panel.
inline float conveyorDutyForPot(uint16_t raw, uint16_t low, uint16_t high, float floor) {
  if (raw <= low) return floor;
  if (raw >= high) return 1.0f;
  return floor + (1.0f - floor) * (raw - low) / (high - low);
}

}  // namespace ballpoint
