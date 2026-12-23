#pragma once

#include <algorithm>

#include "../ball_passage.h"

namespace ballpoint {

struct ColorCalibration {
  uint16_t enter = 50;
  uint16_t exit = 48;
  ColorProfile colors{};
};

class ColorAutotune {
 public:
  static constexpr unsigned kBaselineSamples = 32;
  static constexpr unsigned kBallsPerColor = 10;
  static constexpr unsigned kTotalBalls = 3 * kBallsPerColor;
  static constexpr uint32_t kBatchPauseMs = 5000;
  enum class Event {
    None, BaselineReady, FeedReady, IgnoreSmall, RetryClipped, RetryWeak, Accepted, BatchDone, Complete, Failed
  };

  explicit ColorAutotune(BallSensor::Gain gain = BallSensor::Gain::X16)
      : minimumClearRise_(gain == BallSensor::Gain::X16 ? 10u : 4u) {}

  static BallColor batchColor(unsigned batch) { return kCalibrationColors[profileSlotForBatch(batch)]; }

  Event update(const RgbcSample& sample, uint32_t now) {
    if (phase_ == Phase::Baseline) {
      emptyMin_ = std::min(emptyMin_, sample.clear);
      emptyMax_ = std::max(emptyMax_, sample.clear);
      background_.red += float(sample.red) / kBaselineSamples;
      background_.green += float(sample.green) / kBaselineSamples;
      background_.blue += float(sample.blue) / kBaselineSamples;
      if (++baselineCount_ != kBaselineSamples) return Event::None;
      const unsigned noise = emptyMax_ - emptyMin_;
      const unsigned confirmGate = emptyMax_ + std::max(minimumClearRise_, noise + 2u);
      if (confirmGate >= BallSensor::kSaturationCount) return fail("empty chute is too bright or unstable");
      gate_ = uint16_t(emptyMax_ + std::max(3u, noise + 2u));
      confirmGate_ = uint16_t(confirmGate);
      startBatch(now);
      return Event::BaselineReady;
    }

    if (!driving()) return Event::None;
    if (chuteClear(sample)) {
      timingBlockage_ = false;
    } else if (!timingBlockage_) {
      timingBlockage_ = true;
      blockedSince_ = now;
    } else if (now - blockedSince_ >= kBlockedMs) {
      return fail("chute blocked for 3 seconds; previous calibration kept");
    }
    if (!feeding()) return Event::None;

    if (sample.clear >= gate_) {
      if (passFrames_++ == 0) passStartedAt_ = now;
      if (sample.clear > peak_.clear) peak_ = sample;
      if (std::max({sample.red, sample.green, sample.blue, sample.clear}) < BallSensor::kSaturationCount) {
        sawUnclipped_ = true;
        ColorPoint point{};
        if (sample.clear > bestSample_.clear && reflectedColor(sample, background_, point)) {
          bestSample_ = sample;
          bestPoint_ = point;
        }
      }
    } else if (peak_.clear != 0 && chuteClear(sample)) {
      return finishPass(now);
    }
    return Event::None;
  }

  Event advance(uint32_t now, bool speedReady, const RgbcSample& sample) {
    if (phase_ == Phase::BetweenBatches && now - phaseAt_ >= kBatchPauseMs) {
      if (!chuteClear(sample)) return fail("chute did not clear between colors; previous calibration kept");
      startBatch(now);
    } else if (phase_ == Phase::Starting) {
      if (speedReady && chuteClear(sample)) {
        phase_ = Phase::Feeding;
        phaseAt_ = now;
        return Event::FeedReady;
      }
      if (now - phaseAt_ >= kStartTimeoutMs) return fail("conveyor did not reach feed speed; previous calibration kept");
    } else if (feeding() && now - phaseAt_ >= kFeedTimeoutMs) {
      return fail("no usable ball for 60 seconds; previous calibration kept");
    }
    return Event::None;
  }

  bool ready() const { return gate_ != 0; }
  bool driving() const { return phase_ == Phase::Starting || feeding(); }
  bool feeding() const { return phase_ == Phase::Feeding; }
  unsigned count() const { return count_; }
  BallColor expectedColor() const { return batchColor(std::min(count_ / kBallsPerColor, 2u)); }
  uint16_t emptyMin() const { return emptyMin_; }
  uint16_t emptyMax() const { return emptyMax_; }
  uint16_t gate() const { return gate_; }
  uint16_t confirmGate() const { return confirmGate_; }
  uint16_t lastPeak() const { return lastPeak_; }
  unsigned lastFrames() const { return lastFrames_; }
  uint32_t lastPassMs() const { return lastPassMs_; }
  const RgbcSample& lastSample() const { return lastSample_; }
  const ColorPoint& background() const { return background_; }
  const char* failure() const { return failure_; }
  const ColorCalibration& calibration() const { return calibration_; }

 private:
  enum class Phase { Baseline, Starting, Feeding, BetweenBatches, Finished };
  static constexpr uint32_t kStartTimeoutMs = 8000;
  static constexpr uint32_t kFeedTimeoutMs = 60000;
  static constexpr uint32_t kBlockedMs = 3000;
  // Storage and classification use RED, GREEN, BLUE. Feed the weakest color first.
  static constexpr unsigned profileSlotForBatch(unsigned batch) { return 2u - batch; }

  bool chuteClear(const RgbcSample& sample) const { return sample.clear <= emptyMax_ + 1; }

  void startBatch(uint32_t now) {
    phase_ = Phase::Starting;
    phaseAt_ = now;
    timingBlockage_ = false;
  }

  Event fail(const char* reason) {
    phase_ = Phase::Finished;
    failure_ = reason;
    return Event::Failed;
  }

  Event finishPass(uint32_t now) {
    lastPeak_ = peak_.clear;
    lastFrames_ = passFrames_;
    lastPassMs_ = now - passStartedAt_;
    const bool usable = bestSample_.clear != 0;
    lastSample_ = usable ? bestSample_ : peak_;
    const bool hadUnclipped = sawUnclipped_;
    peak_ = {};
    bestSample_ = {};
    passFrames_ = 0;
    sawUnclipped_ = false;
    // Keep marginal peaks in the log, but don't let them advance the batch.
    if (lastPeak_ < confirmGate_ || (usable && lastSample_.clear < confirmGate_)) return Event::IgnoreSmall;
    if (!usable) return hadUnclipped ? Event::RetryWeak : Event::RetryClipped;

    weakestPeak_ = std::min(weakestPeak_, lastSample_.clear);
    const unsigned profileSlot = profileSlotForBatch(count_ / kBallsPerColor);
    points_[profileSlot * kBallsPerColor + count_ % kBallsPerColor] = bestPoint_;
    ++count_;
    phaseAt_ = now;
    if (count_ < kTotalBalls) {
      if (count_ % kBallsPerColor != 0) return Event::Accepted;
      phase_ = Phase::BetweenBatches;
      return Event::BatchDone;
    }
    phase_ = Phase::Finished;
    const unsigned gap = weakestPeak_ - emptyMax_;
    calibration_.exit = uint16_t(emptyMax_ + gap / 3);
    calibration_.enter = uint16_t(emptyMax_ + 2 * gap / 3);
    for (unsigned color = 0; color < 3; ++color) {
      const unsigned first = color * kBallsPerColor;
      auto& center = calibration_.colors.centers[color];
      for (unsigned i = first; i < first + kBallsPerColor; ++i) {
        center.red += points_[i].red / kBallsPerColor;
        center.green += points_[i].green / kBallsPerColor;
        center.blue += points_[i].blue / kBallsPerColor;
      }
      float spread = 0.0f;
      for (unsigned i = first; i < first + kBallsPerColor; ++i) {
        spread = std::max(spread, colorDistance(center, points_[i]));
      }
      calibration_.colors.radii[color] = spread + 0.025f;
    }
    if (!calibration_.colors.valid()) {
      return fail("color ranges overlap; previous calibration kept");
    }
    return Event::Complete;
  }

  ColorPoint background_{};
  ColorPoint points_[kTotalBalls]{};
  ColorCalibration calibration_{};
  RgbcSample peak_{};
  RgbcSample bestSample_{};
  ColorPoint bestPoint_{};
  RgbcSample lastSample_{};
  const char* failure_ = "";
  unsigned baselineCount_ = 0;
  unsigned count_ = 0;
  unsigned minimumClearRise_;
  unsigned passFrames_ = 0;
  unsigned lastFrames_ = 0;
  Phase phase_ = Phase::Baseline;
  uint32_t phaseAt_ = 0;
  uint32_t blockedSince_ = 0;
  uint32_t passStartedAt_ = 0;
  uint32_t lastPassMs_ = 0;
  uint16_t emptyMin_ = UINT16_MAX;
  uint16_t emptyMax_ = 0;
  uint16_t weakestPeak_ = UINT16_MAX;
  uint16_t gate_ = 0;
  uint16_t confirmGate_ = 0;
  uint16_t lastPeak_ = 0;
  bool sawUnclipped_ = false;
  bool timingBlockage_ = false;
};

}  // namespace ballpoint
