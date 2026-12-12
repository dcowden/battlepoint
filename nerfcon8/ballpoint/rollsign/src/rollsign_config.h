#pragma once

#include <stdint.h>

#ifndef ROLLSIGN_LAST_POSITION
#define ROLLSIGN_LAST_POSITION 0
#endif

namespace rollsign {

// Set to the last usable pitch position, before the physical end of the belt.
static_assert(ROLLSIGN_LAST_POSITION >= 0 && ROLLSIGN_LAST_POSITION <= INT16_MAX, "Invalid far-end position");
constexpr int16_t kLastPosition = ROLLSIGN_LAST_POSITION;

constexpr uint32_t kBaud = 115200;
constexpr uint16_t kSensorFilterUs = 300;
constexpr uint16_t kStallMs = 1500;
constexpr uint16_t kReversalMs = 70;
constexpr uint16_t kTravelTimeoutMs = 30000;
constexpr uint8_t kLimitExitPitches = 4;
constexpr uint8_t kHomeSearchPitches = 12;

// Bench starting values. Current targets are 10-bit ADC counts, not milliamps.
constexpr uint8_t kDriveDuty = 100;
constexpr uint8_t kHomeDuty = 80;
constexpr uint8_t kMaxTensionDuty = 70;
constexpr uint16_t kTravelTension = 32;
constexpr uint16_t kHoldTension = 16;
constexpr uint8_t kCurrentIntervalMs = 2;
constexpr int16_t kTensionIntegralScale = 64;

}  // namespace rollsign
