#pragma once

#include <stdint.h>

namespace ballpoint {

constexpr uint8_t kConveyorEncoderSlots = 36;
constexpr uint32_t kConveyorMinLevelUs = 500;
constexpr uint32_t kConveyorSlowPulsePeriodUs = 250000;
constexpr uint32_t kConveyorFeedbackTimeoutUs = 3 * kConveyorSlowPulsePeriodUs;
constexpr double kConveyorMaxRpm = 175.0;
constexpr double kMicrosPerMinute = 60000000.0;
constexpr double kConveyorMinRpm = kMicrosPerMinute / kConveyorEncoderSlots / kConveyorSlowPulsePeriodUs;
constexpr double kConveyorPotMinRpm = 40.0;
constexpr double kConveyorLowTuneRpm = 20.0;
constexpr double kGameSpeedFloorLowRpm = 30.0;
constexpr double kGameSpeedFloorHighRpm = 120.0;
constexpr uint16_t kConveyorDefaultStartupPermille = 750;
constexpr uint16_t kConveyorDefaultHold20Permille = 702;

inline double conveyorTargetRpm(uint16_t raw, uint16_t low, uint16_t high) {
  if (raw <= low) return kConveyorPotMinRpm;
  if (raw >= high) return kConveyorMaxRpm;
  return kConveyorPotMinRpm + (kConveyorMaxRpm - kConveyorPotMinRpm) * (raw - low) / (high - low);
}

inline double conveyorDriveDutyEstimate(double rpm, double hold20 = kConveyorDefaultHold20Permille / 1000.0) {
  // Fit from encoder averages of 39.5 RPM at 76% PWM and 87.9 RPM at 90% PWM.
  constexpr double kFrictionDuty = 0.645;
  constexpr double kVelocityFeedforwardGain = 0.00285;  // Duty fraction per RPM.
  if (rpm <= 0.0) return 0.0;
  constexpr double kCruiseAnchorRpm = 75.0;
  const double dutyAt20 = kFrictionDuty + kVelocityFeedforwardGain * kConveyorLowTuneRpm;
  const double rpmForBlend = rpm > kConveyorLowTuneRpm ? rpm : kConveyorLowTuneRpm;
  const double blend = rpmForBlend < kCruiseAnchorRpm ?
      (kCruiseAnchorRpm - rpmForBlend) / (kCruiseAnchorRpm - kConveyorLowTuneRpm) : 0.0;
  const double duty = kFrictionDuty + kVelocityFeedforwardGain * rpm + (hold20 - dutyAt20) * blend;
  return duty < 1.0 ? duty : 1.0;
}

inline double conveyorStartupDuty(double nominalDuty, double startup = kConveyorDefaultStartupPermille / 1000.0) {
  return nominalDuty > startup ? nominalDuty : startup;
}

inline double conveyorTrackingDuty(double targetRpm, double closedLoopDuty, double startupDuty, uint64_t edgeAgeUs) {
  if (targetRpm <= 0.0 || edgeAgeUs >= kConveyorFeedbackTimeoutUs) return 0.0;
  if (targetRpm >= kConveyorPotMinRpm || closedLoopDuty >= startupDuty) return closedLoopDuty;
  // A single slow window can be normal. Apply breakaway duty after two and a half
  // expected windows, while the encoder watchdog can still stop the motor on time.
  const double expectedPulseUs = kMicrosPerMinute / kConveyorEncoderSlots / targetRpm;
  return edgeAgeUs >= 2.5 * expectedPulseUs ? startupDuty : closedLoopDuty;
}

struct ConveyorEncoderReading {
  uint32_t count;
  uint64_t lastEdgeUs;
  uint32_t periodUs;
};

class ConveyorPulseFilter {
 public:
  void begin(bool high, uint64_t nowUs) {
    high_ = high;
    levelSinceUs_ = nowUs;
    armed_ = false;
  }

  bool update(bool high, uint64_t nowUs, uint64_t& risingUs) {
    if (high == high_) return false;

    const uint64_t previousSinceUs = levelSinceUs_;
    high_ = high;
    levelSinceUs_ = nowUs;
    if (nowUs - previousSinceUs < kConveyorMinLevelUs) return false;

    // A transition to HIGH completes a qualified LOW and arms the next pulse.
    if (high) {
      armed_ = true;
      return false;
    }
    if (!armed_) return false;

    armed_ = false;
    risingUs = previousSinceUs;
    return true;
  }

 private:
  uint64_t levelSinceUs_ = 0;
  bool high_ = false;
  bool armed_ = false;
};

inline double conveyorMeasuredRpm(const ConveyorEncoderReading& reading, uint64_t nowUs) {
  const uint64_t ageUs = nowUs - reading.lastEdgeUs;
  if (reading.periodUs == 0 || ageUs >= kConveyorFeedbackTimeoutUs) return 0.0;
  // Once an edge is late, the last completed interval overestimates the speed.
  const uint64_t periodUs = ageUs > reading.periodUs ? ageUs : reading.periodUs;
  return kMicrosPerMinute / kConveyorEncoderSlots / periodUs;
}

class ConveyorLowSpeedFeedback {
 public:
  void begin(const ConveyorEncoderReading& reading, double targetRpm) {
    last_ = reading;
    periodUs_ = kMicrosPerMinute / kConveyorEncoderSlots / targetRpm;
  }

  double update(const ConveyorEncoderReading& reading, uint64_t nowUs) {
    const uint32_t edges = reading.count - last_.count;
    if (edges != 0 && reading.lastEdgeUs > last_.lastEdgeUs) {
      const double intervalUs = double(reading.lastEdgeUs - last_.lastEdgeUs) / edges;
      periodUs_ += (intervalUs - periodUs_) * 0.25;
      last_ = reading;
    }
    const double ageUs = double(nowUs - reading.lastEdgeUs);
    if (ageUs >= kConveyorFeedbackTimeoutUs) return 0.0;
    const double effectivePeriod = ageUs > periodUs_ ? ageUs : periodUs_;
    return kMicrosPerMinute / kConveyorEncoderSlots / effectivePeriod;
  }

 private:
  ConveyorEncoderReading last_{};
  double periodUs_ = kConveyorSlowPulsePeriodUs;
};

enum class ConveyorState { Stopped, Starting, Tracking, EncoderFault };

class ConveyorRun {
 public:
  ConveyorState update(bool requested, uint64_t nowUs, uint32_t edgeCount, bool feedbackValid) {
    if (!requested) {
      state_ = ConveyorState::Stopped;
      return state_;
    }

    switch (state_) {
      case ConveyorState::Stopped:
        startedAtUs_ = nowUs;
        startEdgeCount_ = edgeCount;
        state_ = ConveyorState::Starting;
        break;
      case ConveyorState::Starting:
        if (nowUs - startedAtUs_ >= kConveyorFeedbackTimeoutUs) {
          state_ = ConveyorState::EncoderFault;
        } else if (edgeCount - startEdgeCount_ >= 2 && feedbackValid) {
          state_ = ConveyorState::Tracking;
        }
        break;
      case ConveyorState::Tracking:
        if (!feedbackValid) state_ = ConveyorState::EncoderFault;
        break;
      case ConveyorState::EncoderFault:
        break;
    }
    return state_;
  }

 private:
  ConveyorState state_ = ConveyorState::Stopped;
  uint64_t startedAtUs_ = 0;
  uint32_t startEdgeCount_ = 0;
};

}  // namespace ballpoint
