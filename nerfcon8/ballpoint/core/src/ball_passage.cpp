#include "ball_passage.h"

#include <algorithm>
#include <cmath>

namespace ballpoint {
namespace {

constexpr float kMinimumColorSaturation = 0.25f;
constexpr float kMinimumReflectedChannel = 2.0f;
constexpr float kBackgroundWeight = 1.0f / 16.0f;
constexpr float kColorExtrapolationLimit = 0.15f;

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

bool reflectedColor(const RgbcSample& sample, const ColorPoint& background, ColorPoint& point) {
  const float red = std::max(0.0f, sample.red - background.red);
  const float green = std::max(0.0f, sample.green - background.green);
  const float blue = std::max(0.0f, sample.blue - background.blue);
  const float sum = red + green + blue;
  // For a labeled or calibrated passage the Clear gate already establishes presence.
  // Keep small RGB changes so the fitted color ranges can reveal whether they separate.
  if (sum <= 0.0f) return false;
  point = {red / sum, green / sum, blue / sum};
  return true;
}

float colorDistance(const ColorPoint& a, const ColorPoint& b) {
  const float red = a.red - b.red;
  const float green = a.green - b.green;
  const float blue = a.blue - b.blue;
  return std::sqrt(red * red + green * green + blue * blue);
}

bool ColorProfile::valid() const {
  for (unsigned i = 0; i < 3; ++i) {
    const auto& point = centers[i];
    for (float channel : {point.red, point.green, point.blue}) {
      if (!(channel >= 0.0f && channel <= 1.0f)) return false;
    }
    if (std::fabs(point.red + point.green + point.blue - 1.0f) > 0.001f ||
        !(radii[i] > 0.0f && radii[i] <= 1.0f)) return false;
    for (unsigned j = 0; j < i; ++j) {
      if (colorDistance(point, centers[j]) <= radii[i] + radii[j]) return false;
    }
  }
  return true;
}

BallColor ColorProfile::classify(const ColorPoint& point) const {
  unsigned nearestColor = 0;
  float nearestDistance = 2.0f;
  float runnerUpDistance = 2.0f;
  for (unsigned i = 0; i < 3; ++i) {
    const float distance = colorDistance(point, centers[i]);
    if (distance <= radii[i]) return kCalibrationColors[i];
    if (distance < nearestDistance) {
      runnerUpDistance = nearestDistance;
      nearestDistance = distance;
      nearestColor = i;
    } else {
      runnerUpDistance = std::min(runnerUpDistance, distance);
    }
  }
  // A pass may look different at game speed. Extend a calibrated range only
  // when it is still close and clearly separated from the next best match.
  if (nearestDistance <= radii[nearestColor] + kColorExtrapolationLimit &&
      2.0f * nearestDistance < runnerUpDistance) return kCalibrationColors[nearestColor];
  return BallColor::Unknown;
}

void BallPassageDetector::setColorProfile(const ColorProfile& profile) {
  profile_ = profile;
  useProfile_ = profile_.valid();
  reset();
}

bool BallPassageDetector::update(const RgbcSample& sample, BallPassage& event) {
  if (sample.clear <= exitThreshold_) {
    const bool completed = state_ == State::Capturing;
    if (completed) {
      BallColor color = BallColor::Unknown;
      if (peakUsable_ && useProfile_) {
        ColorPoint point{};
        if (reflectedColor(peak_, background_, point)) color = profile_.classify(point);
      } else if (peakUsable_) {
        color = classify(std::max(0.0f, peak_.red - background_.red),
                         std::max(0.0f, peak_.green - background_.green),
                         std::max(0.0f, peak_.blue - background_.blue));
      }
      event = {color, peak_};
    } else {
      // Seed from the first empty reading after reset, then track slow changes between balls.
      const float weight = state_ == State::Ready ? kBackgroundWeight : 1.0f;
      background_.red += weight * (sample.red - background_.red);
      background_.green += weight * (sample.green - background_.green);
      background_.blue += weight * (sample.blue - background_.blue);
    }
    state_ = State::Ready;
    return completed;
  }

  if (sample.clear < enterThreshold_) return false;
  if (state_ == State::WaitingForEmpty) state_ = State::OccupiedAtStartup;
  if (state_ == State::OccupiedAtStartup) return false;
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
