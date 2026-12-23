#pragma once

#include "ball_sensor.h"

namespace ballpoint {

enum class BallColor { Unknown, Red, Blue, Yellow };

struct BallPassage {
  BallColor color;
  RgbcSample sample;
};

struct ColorPoint {
  float red, green, blue;
};

constexpr BallColor kCalibrationColors[]{BallColor::Red, BallColor::Yellow, BallColor::Blue};

bool reflectedColor(const RgbcSample& sample, const ColorPoint& background, ColorPoint& point);
float colorDistance(const ColorPoint& a, const ColorPoint& b);

struct ColorProfile {
  ColorPoint centers[3]{};
  float radii[3]{};

  bool valid() const;
  BallColor classify(const ColorPoint& point) const;
};

class BallPassageDetector {
 public:
  // Returns a completed passage when Clear returns to the empty range.
  bool update(const RgbcSample& sample, BallPassage& event);
  bool setThresholds(int32_t enter, int32_t exit);
  void setColorProfile(const ColorProfile& profile);
  void reset();

  uint16_t enterThreshold() const { return enterThreshold_; }
  uint16_t exitThreshold() const { return exitThreshold_; }
  const ColorPoint& background() const { return background_; }
  bool occupied() const { return state_ == State::Capturing || state_ == State::OccupiedAtStartup; }

 private:
  enum class State { WaitingForEmpty, OccupiedAtStartup, Ready, Capturing };
  uint16_t enterThreshold_ = 430;
  uint16_t exitThreshold_ = 200;
  State state_ = State::WaitingForEmpty;
  ColorPoint background_{};
  ColorProfile profile_{};
  bool useProfile_ = false;
  RgbcSample peak_{};
  bool peakUsable_ = false;
};

}  // namespace ballpoint
