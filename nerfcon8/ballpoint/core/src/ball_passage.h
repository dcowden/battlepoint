#pragma once

#include "ball_sensor.h"

namespace ballpoint {

enum class BallColor { Unknown, Red, Blue, Yellow };

struct BallPassage {
  BallColor color;
  RgbcSample sample;
};

class BallPassageDetector {
 public:
  // Returns a completed passage when Clear returns to the empty range.
  bool update(const RgbcSample& sample, BallPassage& event);
  bool setThresholds(int32_t enter, int32_t exit);
  void reset();

  uint16_t enterThreshold() const { return enterThreshold_; }
  uint16_t exitThreshold() const { return exitThreshold_; }

 private:
  enum class State { WaitingForEmpty, Ready, Capturing };
  struct Background {
    float red;
    float green;
    float blue;
  };

  uint16_t enterThreshold_ = 430;
  uint16_t exitThreshold_ = 200;
  State state_ = State::WaitingForEmpty;
  Background background_{};
  RgbcSample peak_{};
  bool peakUsable_ = false;
};

}  // namespace ballpoint
