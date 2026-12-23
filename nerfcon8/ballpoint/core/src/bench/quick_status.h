#pragma once

#include <stdint.h>

namespace ballpoint {

class QuickStatus {
 public:
  bool press(uint32_t now) {
    if (pending_ && now - pressedAt_ < kDoubleTapMs) {
      pending_ = false;
      streaming_ = !streaming_;
      lastPrintAt_ = now;
      return streaming_;
    }

    const bool print = finish(now);
    pending_ = true;
    pressedAt_ = now;
    return print;
  }

  bool finish(uint32_t now) {
    if (!pending_) return false;
    pending_ = false;
    lastPrintAt_ = now;
    return true;
  }

  bool pending() const { return pending_; }

  bool poll(uint32_t now) {
    if (pending_) return now - pressedAt_ >= kDoubleTapMs && finish(now);
    if (!streaming_ || now - lastPrintAt_ < kIntervalMs) return false;
    lastPrintAt_ = now;
    return true;
  }

 private:
  static constexpr uint32_t kDoubleTapMs = 400;
  static constexpr uint32_t kIntervalMs = 1000;
  uint32_t pressedAt_ = 0;
  uint32_t lastPrintAt_ = 0;
  bool pending_ = false;
  bool streaming_ = false;
};

}  // namespace ballpoint
