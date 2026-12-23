#pragma once

#include "panel_protocol.h"

namespace ballpoint {
namespace panel {

constexpr uint8_t kUnusedPin = 0xFF;
constexpr uint8_t kPinsPerControl = 8;
constexpr uint8_t kProfileControlSize = 2 + kPinsPerControl;
constexpr size_t kProfileSize = 6 + kProfileControlSize * kMaxControls + 1;

enum class InputType : uint8_t { Pot = 1, TeamSwitch = 2, BcdPair = 3, Button = 4, BcdScan = 5 };
constexpr uint16_t kAttiny1614Inputs = 0x0FF0;  // PA4–PA7, PB0–PB3.
constexpr uint16_t kAttiny1624Inputs = 0x0CFE;  // PA1–PA7, PB2–PB3.

struct Input {
  uint8_t id;
  InputType type;
  uint8_t pins[kPinsPerControl];
};

struct Profile {
  uint8_t moduleId;
  uint8_t address;
  uint8_t count;
  Input inputs[kMaxControls];
};

inline uint8_t pinCount(InputType type) {
  switch (type) {
    case InputType::Pot:
    case InputType::Button: return 1;
    case InputType::TeamSwitch: return 2;
    case InputType::BcdPair: return 8;
    case InputType::BcdScan: return 6;
  }
  return 0;
}

inline bool decodeProfile(const uint8_t (&bytes)[kProfileSize], Profile& profile,
                          uint16_t availablePins = kAttiny1614Inputs) {
  if (bytes[0] != 'B' || bytes[1] != 'P' || bytes[2] != kVersion || bytes[3] == 0 ||
      !validAddress(bytes[4]) || bytes[5] == 0 || bytes[5] > kMaxControls ||
      crc8(bytes, sizeof(bytes) - 1) != bytes[sizeof(bytes) - 1]) return false;

  Profile decoded{bytes[3], bytes[4], bytes[5], {}};
  uint16_t usedPins = 0;
  for (uint8_t i = 0; i < decoded.count; ++i) {
    const uint8_t* entry = bytes + 6 + i * kProfileControlSize;
    Input& input = decoded.inputs[i];
    input.id = entry[0];
    input.type = static_cast<InputType>(entry[1]);
    const uint8_t count = pinCount(input.type);
    if (input.id == 0 || count == 0) return false;
    for (uint8_t prior = 0; prior < i; ++prior) {
      if (decoded.inputs[prior].id == input.id) return false;
    }
    for (uint8_t p = 0; p < kPinsPerControl; ++p) {
      const uint8_t pin = entry[2 + p];
      input.pins[p] = pin;
      if (p >= count) {
        if (pin != kUnusedPin) return false;
        continue;
      }
      if (pin > 11 || (input.type == InputType::Pot && pin > 9)) return false;
      const uint16_t mask = uint16_t(1u << pin);
      if (!(availablePins & mask)) return false;
      if (usedPins & mask) return false;
      usedPins |= mask;
    }
  }
  profile = decoded;
  return true;
}

inline int16_t scalePot(uint16_t raw) { return int16_t((uint32_t(raw) * 1024 + 511) / 1023); }

inline int16_t teamValue(bool red, bool blue) {
  if (red && blue) return kUnavailable;
  if (red) return -1;
  return blue ? 1 : 0;
}

inline int16_t bcdValue(uint8_t tens, uint8_t ones) {
  return tens <= 9 && ones <= 9 ? int16_t(tens * 10 + ones) : kUnavailable;
}

class StableInput {
public:
  int16_t update(int16_t sample, uint32_t now) {
    if (sample != candidate_) {
      candidate_ = sample;
      changedAt_ = now;
    }
    if (now - changedAt_ >= 20) stable_ = candidate_;
    return stable_;
  }

private:
  int16_t candidate_ = kUnavailable;
  int16_t stable_ = kUnavailable;
  uint32_t changedAt_ = 0;
};

}  // namespace panel
}  // namespace ballpoint
