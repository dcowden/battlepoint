#include <assert.h>
#include <math.h>

#include "../core/src/conveyor_speed.h"
#include "../core/src/bench/conveyor_step.h"

using namespace ballpoint;

void potSelectsRpmAcrossCalibratedAdcRange() {
  assert(conveyorTargetRpm(50, 100, 3900) == 40.0);
  assert(conveyorTargetRpm(4000, 100, 3900) == 175.0);
  assert(conveyorTargetRpm(2000, 100, 3900) == 107.5);
  assert(conveyorTargetRpm(0, 0, 4095) == 40.0);
  assert(conveyorTargetRpm(4095, 0, 4095) == 175.0);
}

void dutyEstimateUsesFrictionAndProportionalVelocityFeedforward() {
  assert(conveyorDriveDutyEstimate(0.0) == 0.0);
  assert(fabs(conveyorDriveDutyEstimate(40.0) - 0.759) < 0.0001);
  assert(fabs(conveyorDriveDutyEstimate(100.0) - 0.93) < 0.0001);
  assert(conveyorDriveDutyEstimate(175.0) == 1.0);
}

void startupProvidesBreakawayDutyWithoutRestrictingHighSpeed() {
  assert(conveyorStartupDuty(conveyorDriveDutyEstimate(30.0)) == 0.75);
  assert(fabs(conveyorStartupDuty(conveyorDriveDutyEstimate(40.0)) - 0.759) < 0.0001);
  assert(fabs(conveyorStartupDuty(conveyorDriveDutyEstimate(100.0)) - 0.93) < 0.0001);
  assert(conveyorStartupDuty(conveyorDriveDutyEstimate(175.0)) == 1.0);
}

void lowSpeedTuningAnchorsTheHoldDutyAndKeepsTheUpperCurve() {
  assert(conveyorDriveDutyEstimate(0.0, 0.765) == 0.0);
  assert(fabs(conveyorDriveDutyEstimate(20.0, 0.765) - 0.765) < 0.0001);
  assert(conveyorDriveDutyEstimate(40.0, 0.765) > 0.759);
  assert(fabs(conveyorDriveDutyEstimate(75.0, 0.765) - conveyorDriveDutyEstimate(75.0)) < 0.0001);
  assert(fabs(conveyorStartupDuty(0.765, 0.865) - 0.865) < 0.0001);
  assert(conveyorStartupDuty(0.93, 0.865) == 0.93);
}

void rpmUsesPulseIntervalAndExpiresWithoutEdges() {
  const ConveyorEncoderReading reading{12, 1'000'000, 250'000};
  assert(fabs(conveyorMeasuredRpm(reading, 1'250'000) - 6.667) < 0.001);
  assert(fabs(conveyorMeasuredRpm(reading, 1'500'000) - 3.333) < 0.001);
  assert(conveyorMeasuredRpm(reading, 1'750'000) == 0.0);
  assert(conveyorMeasuredRpm({1, 1'000'000, 0}, 1'000'001) == 0.0);
  assert(fabs(conveyorMeasuredRpm({12, 1'000'000, 9'524}, 1'001'000) - 175.0) < 0.01);
}

void lowSpeedFeedbackBlendsFreshIntervalsAndSlowsWhenAnEdgeIsLate() {
  ConveyorLowSpeedFeedback feedback;
  const ConveyorEncoderReading start{2, 100'000, 28'000};
  feedback.begin(start, 20.0);
  assert(fabs(feedback.update(start, 130'000) - 20.0) < 0.001);
  const ConveyorEncoderReading next{3, 150'000, 50'000};
  assert(fabs(feedback.update(next, 150'000) - 22.222) < 0.001);
  assert(fabs(feedback.update(next, 250'000) - 16.667) < 0.001);
  assert(feedback.update(next, 900'000) == 0.0);
}

void countsOnePulseOnRemovalAndKeepsTheRisingTimestamp() {
  ConveyorPulseFilter filter;
  uint64_t risingUs = 0;
  filter.begin(true, 1'000);
  assert(!filter.update(false, 10'000, risingUs));  // Already blocked at startup.
  assert(!filter.update(true, 20'000, risingUs));
  assert(!filter.update(true, 23'800, risingUs));  // Duplicate callback at the same level.
  assert(filter.update(false, 24'000, risingUs));
  assert(risingUs == 20'000);
  assert(!filter.update(false, 25'000, risingUs));
}

void rejectsShortHighPulsesAndShortLowRearms() {
  ConveyorPulseFilter filter;
  uint64_t risingUs = 0;
  filter.begin(false, 1'000);
  assert(!filter.update(true, 2'000, risingUs));
  assert(!filter.update(false, 2'200, risingUs));  // Short HIGH.
  assert(!filter.update(true, 2'300, risingUs));
  assert(filter.update(false, 7'000, risingUs));
  assert(risingUs == 2'300);

  assert(!filter.update(true, 7'200, risingUs));  // Short LOW cannot rearm.
  assert(!filter.update(false, 10'200, risingUs));
  assert(!filter.update(true, 11'200, risingUs));
  assert(filter.update(false, 11'700, risingUs));
  assert(risingUs == 11'200);
}

void countsAllWindowsAtFullSpeed() {
  ConveyorPulseFilter filter;
  uint64_t risingUs = 0;
  filter.begin(false, 0);
  for (unsigned window = 0; window < kConveyorEncoderSlots; ++window) {
    const uint64_t atUs = 1'000 + 9'524 * window;
    assert(!filter.update(true, atUs, risingUs));
    assert(filter.update(false, atUs + 1'500, risingUs));
    assert(risingUs == atUs);
  }
}

void waitsForTwoFreshEdgesAndLatchesLossOfFeedback() {
  ConveyorRun run;
  assert(run.update(true, 1'000, 12, true) == ConveyorState::Starting);
  assert(run.update(true, 100'000, 13, true) == ConveyorState::Starting);
  assert(run.update(true, 200'000, 14, true) == ConveyorState::Tracking);
  assert(run.update(true, 950'000, 14, false) == ConveyorState::EncoderFault);
  assert(run.update(true, 960'000, 16, true) == ConveyorState::EncoderFault);
  assert(run.update(false, 970'000, 16, true) == ConveyorState::Stopped);
  assert(run.update(true, 980'000, 16, true) == ConveyorState::Starting);
  assert(run.update(true, 1'730'000, 16, false) == ConveyorState::EncoderFault);
}

void lowSpeedTrackingRecoversFromLateEdgesWithinTheFeedbackWindow() {
  const double hold = 0.74;
  const double startup = 0.83;
  assert(conveyorTrackingDuty(20.0, hold, startup, 83'333) == hold);
  assert(conveyorTrackingDuty(20.0, hold, startup, 208'334) == startup);
  assert(conveyorTrackingDuty(20.0, 0.9, startup, 208'334) == 0.9);
  assert(conveyorTrackingDuty(20.0, hold, startup, 0) == hold);
  assert(conveyorTrackingDuty(20.0, hold, startup, kConveyorFeedbackTimeoutUs) == 0.0);
  assert(conveyorTrackingDuty(75.0, hold, startup, 208'334) == hold);
}

void releaseOverridesStartupAndTracking() {
  ConveyorRun run;
  assert(run.update(true, 1'000, 12, false) == ConveyorState::Starting);
  assert(run.update(false, 2'000, 12, false) == ConveyorState::Stopped);
  assert(run.update(true, 3'000, 13, false) == ConveyorState::Starting);
  assert(run.update(true, 100'000, 15, true) == ConveyorState::Tracking);
  assert(run.update(false, 101'000, 15, true) == ConveyorState::Stopped);
}

void stepMeasuresPeakAndFinalWindow() {
  ConveyorStep step;
  ConveyorStepResult result{};
  assert(!step.start(0.0, 1000, 100));
  assert(!step.start(40.0, 999, 100));
  assert(step.start(40.0, 1000, 100) && step.running());
  assert(!step.start(50.0, 1000, 100));
  assert(step.sample(100, 150.0) && !step.driving());  // Baseline stays out of the statistics.
  assert(step.update(599, result) == ConveyorStepEnd::None && !step.driving());
  assert(step.update(600, result) == ConveyorStepEnd::None && step.driving());
  assert(step.sample(600, 0.0));
  assert(!step.sample(610, 500.0));
  assert(step.sample(650, 48.0));
  assert(step.sample(1350, 50.0));  // Outside the final 20%.
  assert(step.sample(1400, 35.0));
  assert(step.sample(1450, 41.0));
  assert(step.sample(1500, 37.0));
  assert(step.update(1599, result) == ConveyorStepEnd::None);
  assert(step.update(1600, result) == ConveyorStepEnd::Complete && !step.driving());
  assert(step.sample(1600, 32.0) && step.running());  // Coast remains in the trace.
  assert(step.update(3100, result) == ConveyorStepEnd::None && !step.running());
  assert(result.peakRpm == 50.0 && result.overshootRpm() == 10.0);
  assert(result.tailSamples == 3 && result.tailLowRpm == 35.0 && result.tailHighRpm == 41.0);
  assert(fabs(result.tailMeanRpm() - 37.667) < 0.001);
}

void tuneStepsDownToSevenRpmAndStopsAtTheEnd() {
  ConveyorStep step;
  ConveyorStepResult result{};
  assert(step.startTune(100));
  assert(step.update(600, result) == ConveyorStepEnd::None && step.targetRpm() == 100.0);
  assert(step.update(1600, result) == ConveyorStepEnd::Complete && !step.driving());
  assert(result.targetRpm == 100.0);
  assert(step.update(3100, result) == ConveyorStepEnd::None && step.targetRpm() == 175.0);
  assert(step.sample(3100, 160.0));
  assert(step.update(8100, result) == ConveyorStepEnd::Complete);
  assert(result.targetRpm == 175.0 && result.peakRpm == 160.0);
  assert(step.running() && step.targetRpm() == 7.0);
  assert(step.sample(8100, 150.0));
  assert(step.sample(16100 - 50, 4.0));
  assert(step.update(16100, result) == ConveyorStepEnd::Complete);
  assert(result.targetRpm == 7.0 && result.peakRpm == 150.0 && result.overshootRpm() == 3.0);
  assert(step.update(17600, result) == ConveyorStepEnd::None && !step.running());
}

void stepStopsOnStopOrEncoderFault() {
  ConveyorStep step;
  ConveyorStepResult result{};
  assert(step.startTune(100));
  assert(step.abort(ConveyorStepEnd::EncoderFault, result) == ConveyorStepEnd::EncoderFault);
  assert(!step.running() && step.update(5100, result) == ConveyorStepEnd::None);
  assert(step.start(30.0, 2000, 6000));
  assert(step.abort(ConveyorStepEnd::Stopped, result) == ConveyorStepEnd::Stopped);
  assert(!step.running());
}

void speedTestRunsEightContinuousStepsInThirtySeconds() {
  ConveyorStep step;
  ConveyorStepResult result{};
  constexpr uint32_t start = UINT32_MAX - 600;
  constexpr uint32_t driveStart = start + 500;
  const double targets[] = {40, 60, 80, 100, 120, 140, 160, 170};
  assert(step.startSweep(start));
  assert(!step.startSweep(start));
  assert(step.update(driveStart - 1, result) == ConveyorStepEnd::None && !step.driving());
  assert(step.update(driveStart, result) == ConveyorStepEnd::None);
  for (unsigned i = 0; i < 8; ++i) {
    assert(step.driving() && step.targetRpm() == targets[i] && step.durationMs() == 3750);
    const uint32_t nextStep = driveStart + (i + 1) * 3750;
    assert(step.update(nextStep - 1, result) == ConveyorStepEnd::None);
    assert(step.sample(nextStep - 1, targets[i]));
    assert(step.update(nextStep, result) == ConveyorStepEnd::Complete);
    assert(result.targetRpm == targets[i] && result.tailMeanRpm() == targets[i]);
  }
  assert(step.running() && !step.driving());
  assert(step.update(driveStart + 30000 + 1500, result) == ConveyorStepEnd::None && !step.running());
}

void speedTestKeepsItsDeadlineAfterLateUpdatesAndCanBeCancelled() {
  ConveyorStep step;
  ConveyorStepResult result{};
  assert(step.startSweep(0));
  assert(step.update(500, result) == ConveyorStepEnd::None);
  assert(step.update(500 + 8000, result) == ConveyorStepEnd::Complete && step.targetRpm() == 80.0);
  assert(step.update(30499, result) == ConveyorStepEnd::Complete && step.targetRpm() == 170.0);
  assert(step.update(30500, result) == ConveyorStepEnd::Complete && !step.driving());
  assert(step.update(32000, result) == ConveyorStepEnd::None && !step.running());

  assert(step.startSweep(33000));
  assert(step.update(33500, result) == ConveyorStepEnd::None);
  assert(step.abort(ConveyorStepEnd::Stopped, result) == ConveyorStepEnd::Stopped && !step.running());
}

int main() {
  potSelectsRpmAcrossCalibratedAdcRange();
  dutyEstimateUsesFrictionAndProportionalVelocityFeedforward();
  startupProvidesBreakawayDutyWithoutRestrictingHighSpeed();
  lowSpeedTuningAnchorsTheHoldDutyAndKeepsTheUpperCurve();
  rpmUsesPulseIntervalAndExpiresWithoutEdges();
  lowSpeedFeedbackBlendsFreshIntervalsAndSlowsWhenAnEdgeIsLate();
  countsOnePulseOnRemovalAndKeepsTheRisingTimestamp();
  rejectsShortHighPulsesAndShortLowRearms();
  countsAllWindowsAtFullSpeed();
  waitsForTwoFreshEdgesAndLatchesLossOfFeedback();
  lowSpeedTrackingRecoversFromLateEdgesWithinTheFeedbackWindow();
  releaseOverridesStartupAndTracking();
  stepMeasuresPeakAndFinalWindow();
  tuneStepsDownToSevenRpmAndStopsAtTheEnd();
  stepStopsOnStopOrEncoderFault();
  speedTestRunsEightContinuousStepsInThirtySeconds();
  speedTestKeepsItsDeadlineAfterLateUpdatesAndCanBeCancelled();
}
