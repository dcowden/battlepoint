#include <assert.h>

#include "../core/src/bench/receiver_settings.h"

using namespace ballpoint;

namespace {

constexpr RgbcSample kEmpty{13, 10, 6, 30};
constexpr RgbcSample kBalls[]{{24, 12, 7, 42}, {15, 24, 8, 43}, {14, 12, 20, 44}};
constexpr RgbcSample kDimBlue{13, 11, 7, 40};
constexpr BallColor kColors[]{BallColor::Red, BallColor::Yellow, BallColor::Blue};

uint32_t feedEmpty(ColorAutotune& tune) {
  for (unsigned i = 0; i < ColorAutotune::kBaselineSamples; ++i) tune.update(kEmpty, i);
  assert(tune.driving());
  assert(tune.advance(100, true, kEmpty) == ColorAutotune::Event::FeedReady);
  return 100;
}

ColorAutotune::Event pass(ColorAutotune& tune, const RgbcSample& ball, uint32_t& now) {
  tune.update(ball, ++now);
  return tune.update(kEmpty, ++now);
}

void fitsThirtyMovingPassesWithFiveSecondPauses() {
  ColorAutotune tune;
  uint32_t now = feedEmpty(tune);
  assert(tune.ready() && tune.emptyMax() == kEmpty.clear);
  assert(ColorAutotune::kBallsPerColor == 10);
  for (unsigned batch = 0; batch < 3; ++batch) {
    const unsigned color = 2 - batch;  // BLUE, GREEN, RED; profiles use RED, GREEN, BLUE.
    for (unsigned ball = 0; ball < ColorAutotune::kBallsPerColor; ++ball) {
      assert(tune.expectedColor() == kColors[color]);
      const auto expected = ball != 9 ? ColorAutotune::Event::Accepted :
          batch == 2 ? ColorAutotune::Event::Complete : ColorAutotune::Event::BatchDone;
      assert(pass(tune, color == 2 ? kDimBlue : kBalls[color], now) == expected);
    }
    assert(!tune.driving());
    if (batch == 2) break;
    const uint32_t stoppedAt = now;
    assert(pass(tune, kBalls[color], now) == ColorAutotune::Event::None);  // Coasting ball.
    assert(tune.count() == (batch + 1) * 10);
    assert(tune.advance(stoppedAt + 4999, true, kEmpty) == ColorAutotune::Event::None);
    assert(!tune.driving());
    now = stoppedAt + 5000;
    assert(tune.advance(now, false, kEmpty) == ColorAutotune::Event::None);
    assert(tune.driving());
    assert(pass(tune, kBalls[color], now) == ColorAutotune::Event::None);  // Before speed is ready.
    assert(tune.advance(++now, true, kEmpty) == ColorAutotune::Event::FeedReady);
  }
  const auto calibration = tune.calibration();
  assert(calibration.exit > kEmpty.clear && calibration.enter > calibration.exit);
  assert(calibration.enter < kBalls[0].clear);
  BallPassageDetector detector;
  assert(detector.setThresholds(calibration.enter, calibration.exit));
  detector.setColorProfile(calibration.colors);
  BallPassage event{};
  assert(!detector.update(kEmpty, event));
  for (unsigned color = 0; color < 3; ++color) {
    const auto& sample = color == 2 ? kDimBlue : kBalls[color];
    assert(!detector.update(sample, event));
    assert(detector.update(kEmpty, event));
    assert(event.color == kColors[color]);
  }
  assert(!detector.update({24, 21, 17, 45}, event));
  assert(detector.update(kEmpty, event) && event.color == BallColor::Unknown);

  ReceiverSettings settings;
  settings.calibration = calibration;
  settings.stackBrightness = 72;
  settings.fallbackWin = 31;
  settings.fallbackMinRpm = 65.0f;
  settings.sensorHighGain = 1;
  assert(settings.setConveyorDrive(865, 766));
  assert(!settings.setConveyorDrive(1100, 766));
  auto record = encodeSettings(settings);
  ReceiverSettings loaded;
  assert(decodeSettings(record, loaded));
  assert(loaded.calibration.colors.valid() && loaded.stackBrightness == 72 && loaded.fallbackWin == 31);
  assert(loaded.fallbackMinRpm == 65.0f);
  assert(loaded.sensorHighGain == 1);
  assert(loaded.startupPermille() == 865 && loaded.hold20Permille() == 766);
  auto legacy = record;
  legacy.version = 1;
  legacy.settings.fallbackMinRpm = 175.0f;  // This field stored the speed cap in version 1.
  legacy.checksum = settingsChecksum(legacy);
  ReceiverSettings migrated;
  assert(decodeSettings(legacy, migrated) && migrated.fallbackMinRpm == 30.0f);
  assert(migrated.fallbackWin == 31 && migrated.calibration.colors.valid() && migrated.sensorHighGain == 1);
  assert(migrated.startupPermille() == 865 && migrated.hold20Permille() == 766);
  auto previous = record;
  previous.settings.fallbackMinRpm = 20.0f;
  previous.checksum = settingsChecksum(previous);
  assert(decodeSettings(previous, migrated) && migrated.fallbackMinRpm == 30.0f);
  assert(migrated.calibration.colors.valid() && migrated.startupPermille() == 865);
  record.settings.fallbackWin = 91;
  assert(!decodeSettings(record, loaded) && loaded.fallbackWin == 31);
  settings.calibration.exit = settings.calibration.enter;
  assert(!decodeSettings(encodeSettings(settings), loaded));
  settings.calibration = calibration;
  settings.sensorHighGain = 2;
  assert(!decodeSettings(encodeSettings(settings), loaded));
}

void refusesClippedAndIndistinguishableTrainingPasses() {
  ColorAutotune tune;
  uint32_t now = feedEmpty(tune);
  assert(pass(tune, {1, 1, 1, BallSensor::kSaturationCount}, now) == ColorAutotune::Event::RetryClipped);
  assert(pass(tune, {13, 10, 6, 40}, now) == ColorAutotune::Event::RetryWeak);
  assert(tune.count() == 0);
  for (unsigned ball = 1; ball < ColorAutotune::kTotalBalls; ++ball) {
    const auto event = pass(tune, kBalls[0], now);
    if (ball % ColorAutotune::kBallsPerColor == 0) {
      assert(event == ColorAutotune::Event::BatchDone);
      now += ColorAutotune::kBatchPauseMs;
      tune.advance(now, false, kEmpty);
      tune.advance(++now, true, kEmpty);
    } else {
      assert(event == ColorAutotune::Event::Accepted);
    }
  }
  assert(pass(tune, kBalls[0], now) == ColorAutotune::Event::Failed);
  assert(!tune.calibration().colors.valid());
}

void keepsAUsableFrameBesideClippingOrAWeakPeak() {
  ColorAutotune tune;
  uint32_t now = feedEmpty(tune);
  tune.update({1, 1, 1, BallSensor::kSaturationCount}, ++now);
  assert(pass(tune, kBalls[2], now) == ColorAutotune::Event::Accepted);
  assert(tune.lastSample().blue == kBalls[2].blue && tune.lastPeak() == BallSensor::kSaturationCount);
  tune.update({13, 10, 6, 50}, ++now);
  assert(pass(tune, kBalls[2], now) == ColorAutotune::Event::Accepted);
  assert(tune.lastSample().clear == kBalls[2].clear && tune.lastPeak() == 50);
  assert(tune.count() == 2);
}

void ignoresTheMeasuredGreenTailWithoutCountingItAsAnotherBall() {
  using Event = ColorAutotune::Event;
  const RgbcSample empty{57, 44, 26, 132};
  const RgbcSample almostEmpty{57, 44, 26, 133};
  const RgbcSample tail{57, 45, 27, 135};
  const RgbcSample blue{61, 53, 37, 155};
  ColorAutotune tune;
  for (unsigned i = 0; i < ColorAutotune::kBaselineSamples; ++i) tune.update(empty, 16 * i);
  assert(tune.gate() == 135 && tune.confirmGate() == 142);
  assert(tune.advance(600, true, empty) == Event::FeedReady);
  assert(tune.update(blue, 616) == Event::None);
  assert(tune.update(almostEmpty, 632) == Event::Accepted);
  assert(tune.lastFrames() == 1 && tune.lastPassMs() == 16);
  assert(tune.update(tail, 728) == Event::None);
  assert(tune.update({57, 45, 27, 134}, 744) == Event::None);
  assert(tune.update(almostEmpty, 760) == Event::IgnoreSmall);
  assert(tune.count() == 1 && tune.lastPeak() == 135);
  assert(tune.lastFrames() == 1 && tune.lastPassMs() == 32);
  assert(tune.update(blue, 1600) == Event::None);
  assert(tune.update(empty, 1616) == Event::Accepted);
  assert(tune.count() == 2);

  ColorAutotune lowGain(BallSensor::Gain::X4);
  uint32_t now = feedEmpty(lowGain);
  assert(lowGain.confirmGate() == 34);
  assert(pass(lowGain, {13, 11, 7, 34}, now) == Event::Accepted);
}

void stopsForAChuteThatStaysOccupied() {
  ColorAutotune tune;
  const uint32_t now = feedEmpty(tune);
  assert(tune.update(kBalls[0], now + 100) == ColorAutotune::Event::None);
  assert(tune.update(kBalls[0], now + 3099) == ColorAutotune::Event::None);
  assert(tune.update(kBalls[0], now + 3100) == ColorAutotune::Event::Failed);
  assert(!tune.driving());
}

}  // namespace

int main() {
  fitsThirtyMovingPassesWithFiveSecondPauses();
  refusesClippedAndIndistinguishableTrainingPasses();
  keepsAUsableFrameBesideClippingOrAWeakPeak();
  ignoresTheMeasuredGreenTailWithoutCountingItAsAnotherBall();
  stopsForAChuteThatStaysOccupied();
}
