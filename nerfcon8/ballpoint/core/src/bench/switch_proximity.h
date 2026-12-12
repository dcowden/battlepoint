#pragma once

#include "../proximity.h"

namespace ballpoint {

class SwitchProximity final : public Proximity {
 public:
  using ReadPressed = bool (*)(uint8_t pin);

  SwitchProximity(uint8_t pin, Team team, ReadPressed readPressed)
      : pin_(pin), team_(team), readPressed_(readPressed) {}

  TeamCounts poll(uint32_t now) override {
    if (!readPressed_(pin_)) {
      pressing_ = false;
      return {};
    }
    if (!pressing_) {
      pressing_ = true;
      pressedSince_ = now;
    }
    if (now - pressedSince_ < kPressDebounceMs) return {};
    return team_ == Team::Red ? TeamCounts{1, 0} : TeamCounts{0, 1};
  }

 private:
  static constexpr uint32_t kPressDebounceMs = 20;

  const uint8_t pin_;
  const Team team_;
  const ReadPressed readPressed_;
  bool pressing_ = false;
  uint32_t pressedSince_ = 0;
};

}  // namespace ballpoint
