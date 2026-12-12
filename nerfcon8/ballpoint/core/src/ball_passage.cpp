#include "ball_passage.h"

#include <algorithm>

namespace ballpoint {
namespace {

constexpr float kMinimumColorSaturation = 0.25f;
constexpr float kMinimumReflectedChannel = 2.0f;
constexpr float kBackgroundWeight = 1.0f / 16.0f;

BallColor classify(float red, float green, float blue) {
  const float brightest = std::max({red, green, blue});
  const float spread = brightest - std::min({red, green, blue});
  if (brightest < kMinimumReflectedChannel || spread < kMinimumColorSaturation * brightest) {
    return BallColor::Unknown;
  }

  float sector;
  if (brightest == red) {
    sector = (green - blue) / spread;
  } else if (brightest == green) {
    sector = 2.0f + (blue - red) / spread;
  } else {
    sector = 4.0f + (red - green) / spread;
  }
  const float hue = 60.0f * (sector < 0.0f ? sector + 6.0f : sector);
  if (hue >= 345.0f || hue <= 25.0f) return BallColor::Red;
  if (hue >= 32.0f && hue <= 75.0f) return BallColor::Yellow;
  if (hue >= 175.0f && hue <= 270.0f) return BallColor::Blue;
  return BallColor::Unknown;
}

}  // namespace

bool BallPassageDetector::update(const RgbcSample& sample, BallPassage& event) {
  if (sample.clear <= exitThreshold_) {
    const bool completed = state_ == State::Capturing;
    if (completed) {
      const BallColor color = peakUsable_
          ? classify(std::max(0.0f, peak_.red - background_.red),
                     std::max(0.0f, peak_.green - background_.green),
                     std::max(0.0f, peak_.blue - background_.blue))
          : BallColor::Unknown;
      event = {color, peak_};
    } else {
      // Seed from the first empty reading after reset, then track slow changes between balls.
      const float weight = state_ == State::WaitingForEmpty ? 1.0f : kBackgroundWeight;
      background_.red += weight * (sample.red - background_.red);
      background_.green += weight * (sample.green - background_.green);
      background_.blue += weight * (sample.blue - background_.blue);
    }
    state_ = State::Ready;
    return completed;
  }

  if (state_ == State::WaitingForEmpty || sample.clear < enterThreshold_) return false;
  if (state_ == State::Ready) {
    state_ = State::Capturing;
    peak_ = sample;
    peakUsable_ = false;
  }

  if (std::max({sample.red, sample.green, sample.blue, sample.clear}) < BallSensor::kSaturationCount &&
      (!peakUsable_ || sample.clear > peak_.clear)) {
    peak_ = sample;
    peakUsable_ = true;
  }
  return false;
}

bool BallPassageDetector::setThresholds(int32_t enter, int32_t exit) {
  if (exit < 0 || enter <= exit || enter >= BallSensor::kSaturationCount) return false;
  enterThreshold_ = uint16_t(enter);
  exitThreshold_ = uint16_t(exit);
  reset();
  return true;
}

void BallPassageDetector::reset() {
  state_ = State::WaitingForEmpty;
}

}  // namespace ballpoint
