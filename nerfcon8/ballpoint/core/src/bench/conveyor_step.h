#pragma once

#include "../conveyor_speed.h"

namespace ballpoint {

constexpr uint32_t kConveyorStepMinMs = 1000;
constexpr uint32_t kConveyorStepMaxMs = 20000;
constexpr uint32_t kConveyorStepSampleMs = 25;
constexpr uint32_t kConveyorStepBaselineMs = 500;
constexpr uint32_t kConveyorStepCoastMs = 1500;
constexpr double kConveyorSweepTargets[] = {40, 60, 80, 100, 120, 140, 160, 170};
constexpr unsigned kConveyorSweepStepCount = sizeof(kConveyorSweepTargets) / sizeof(kConveyorSweepTargets[0]);
constexpr uint32_t kConveyorSweepStepMs = 30000 / kConveyorSweepStepCount;

enum class ConveyorStepEnd { None, Complete, Stopped, EncoderFault };

struct ConveyorStepResult {
  double targetRpm;
  double initialRpm;
  double lowRpm;
  double peakRpm;
  double tailLowRpm;
  double tailHighRpm;
  double tailSumRpm;
  unsigned samples;
  unsigned tailSamples;

  double overshootRpm() const {
    if (!samples) return 0.0;
    const double beyondTarget = initialRpm <= targetRpm ? peakRpm - targetRpm : targetRpm - lowRpm;
    return beyondTarget > 0.0 ? beyondTarget : 0.0;
  }

  double tailMeanRpm() const { return tailSamples ? tailSumRpm / tailSamples : 0.0; }
};

class ConveyorStep {
 public:
  bool start(double rpm, uint32_t durationMs, uint32_t now) {
    if (running() || !(rpm >= kConveyorMinRpm && rpm <= kConveyorMaxRpm) ||
        durationMs < kConveyorStepMinMs || durationMs > kConveyorStepMaxMs) return false;
    result_ = {};
    result_.targetRpm = rpm;
    driveDurationMs_ = durationMs;
    traceStartedAt_ = now;
    sequence_ = Sequence::Single;
    setPhase(Phase::Baseline, now);
    return true;
  }

  bool startTune(uint32_t now) {
    if (!start(100.0, 1000, now)) return false;
    sequence_ = Sequence::Pulse;
    return true;
  }

  bool startSweep(uint32_t now) {
    if (!start(kConveyorSweepTargets[0], kConveyorSweepStepMs, now)) return false;
    sequence_ = Sequence::Sweep;
    return true;
  }

  bool running() const { return phase_ != Phase::Idle; }
  bool driving() const { return phase_ == Phase::Drive; }
  uint32_t durationMs() const { return driveDurationMs_; }
  uint32_t traceMs(uint32_t now) const { return now - traceStartedAt_; }
  double targetRpm() const { return result_.targetRpm; }

  ConveyorStepEnd update(uint32_t now, ConveyorStepResult& finished) {
    const uint32_t elapsedMs = now - phaseStartedAt_;
    if (phase_ == Phase::Baseline && elapsedMs >= kConveyorStepBaselineMs) {
      if (sequence_ == Sequence::Sweep) sweepStartedAt_ = now;
      setPhase(Phase::Drive, now);
    } else if (phase_ == Phase::Drive && elapsedMs >= driveDurationMs_) {
      finished = result_;
      if (sequence_ == Sequence::Full) {
        startHold(Sequence::Crawl, 7.0, 8000, now);
      } else if (sequence_ == Sequence::Sweep) {
        // Use the original drive start so a late loop cannot extend the sweep.
        const unsigned step = (now - sweepStartedAt_) / kConveyorSweepStepMs;
        if (step < kConveyorSweepStepCount) {
          startHold(Sequence::Sweep, kConveyorSweepTargets[step], kConveyorSweepStepMs,
                    sweepStartedAt_ + step * kConveyorSweepStepMs);
        } else {
          setPhase(Phase::Coast, now);
        }
      } else {
        setPhase(Phase::Coast, now);
      }
      return ConveyorStepEnd::Complete;
    } else if (phase_ == Phase::Coast && elapsedMs >= kConveyorStepCoastMs) {
      if (sequence_ == Sequence::Pulse) {
        startHold(Sequence::Full, kConveyorMaxRpm, 5000, now);
      } else {
        phase_ = Phase::Idle;
      }
    }
    return ConveyorStepEnd::None;
  }

  ConveyorStepEnd abort(ConveyorStepEnd reason, ConveyorStepResult& finished) {
    if (!running()) return ConveyorStepEnd::None;
    finished = result_;
    phase_ = Phase::Idle;
    sequence_ = Sequence::Single;
    return reason;
  }

  bool sample(uint32_t now, double rpm) {
    if (!running() || now - lastSampleAt_ < kConveyorStepSampleMs) return false;
    lastSampleAt_ = now;
    if (!driving()) return true;

    if (result_.samples++ == 0) {
      result_.initialRpm = rpm;
      result_.lowRpm = rpm;
      result_.peakRpm = rpm;
    }
    if (rpm < result_.lowRpm) result_.lowRpm = rpm;
    if (rpm > result_.peakRpm) result_.peakRpm = rpm;

    if (now - phaseStartedAt_ >= driveDurationMs_ - driveDurationMs_ / 5) {
      if (result_.tailSamples++ == 0) {
        result_.tailLowRpm = rpm;
        result_.tailHighRpm = rpm;
      }
      if (rpm < result_.tailLowRpm) result_.tailLowRpm = rpm;
      if (rpm > result_.tailHighRpm) result_.tailHighRpm = rpm;
      result_.tailSumRpm += rpm;
    }
    return true;
  }

 private:
  enum class Phase { Idle, Baseline, Drive, Coast };
  enum class Sequence { Single, Pulse, Full, Crawl, Sweep };

  void startHold(Sequence sequence, double rpm, uint32_t durationMs, uint32_t now) {
    sequence_ = sequence;
    result_ = {};
    result_.targetRpm = rpm;
    driveDurationMs_ = durationMs;
    setPhase(Phase::Drive, now);
  }

  void setPhase(Phase phase, uint32_t now) {
    phase_ = phase;
    phaseStartedAt_ = now;
    lastSampleAt_ = now - kConveyorStepSampleMs;
  }

  ConveyorStepResult result_{};
  Phase phase_ = Phase::Idle;
  uint32_t driveDurationMs_ = 0;
  uint32_t traceStartedAt_ = 0;
  uint32_t sweepStartedAt_ = 0;
  uint32_t phaseStartedAt_ = 0;
  uint32_t lastSampleAt_ = 0;
  Sequence sequence_ = Sequence::Single;
};

}  // namespace ballpoint
