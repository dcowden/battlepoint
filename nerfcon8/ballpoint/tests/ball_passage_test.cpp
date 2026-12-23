#include <assert.h>

#include "../core/src/ball_passage.h"

using namespace ballpoint;

namespace {

constexpr RgbcSample kEmpty{30, 35, 40, 105};
constexpr RgbcSample kRed{650, 150, 120, 930};
constexpr RgbcSample kBlue{110, 140, 670, 960};
constexpr RgbcSample kYellow{730, 590, 100, 1450};

void sameColorBallsCountOnceEach() {
  BallPassageDetector detector;
  BallPassage event{};
  assert(!detector.update(kEmpty, event));
  for (int ball = 0; ball < 2; ++ball) {
    assert(!detector.update(kBlue, event));
    assert(!detector.update({44, 80, 130, 260}, event));  // Within the hysteresis band.
    assert(!detector.update(kBlue, event));
    assert(detector.update(kEmpty, event));
    assert(event.color == BallColor::Blue);
    assert(event.sample.blue == 670);
    assert(!detector.update(kEmpty, event));
  }
}

void peakColorWinsAndAmbiguousPassagesStillGetOneEvent() {
  BallPassageDetector detector;
  BallPassage event{};
  assert(!detector.update(kEmpty, event));
  assert(!detector.update({360, 350, 340, 1050}, event));
  assert(!detector.update(kYellow, event));
  assert(!detector.update({0, 0, 4096, 4096}, event));  // Clipped reading.
  assert(detector.update(kEmpty, event));
  assert(event.color == BallColor::Yellow && event.sample.red == 730);

  assert(!detector.update({350, 350, 350, 1050}, event));
  assert(detector.update(kEmpty, event));
  assert(event.color == BallColor::Unknown);
  assert(!detector.update(kEmpty, event));
}

void resetWaitsForAnEmptyChute() {
  BallPassageDetector detector;
  BallPassage event{};
  assert(!detector.update(kRed, event));  // Occupied at startup.
  assert(!detector.update(kEmpty, event));
  assert(!detector.update(kRed, event));
  detector.reset();  // I2C failure interrupted the passage.
  assert(!detector.update(kRed, event));
  assert(!detector.update(kEmpty, event));
  assert(!detector.update(kRed, event));
  assert(detector.update(kEmpty, event));
  assert(event.color == BallColor::Red);
}

void thresholdsTakeEffectWithoutCountingABallAlreadyInView() {
  BallPassageDetector detector;
  BallPassage event{};
  assert(!detector.setThresholds(200, 200));
  assert(!detector.setThresholds(4096, 300));
  assert(!detector.update(kEmpty, event));
  assert(!detector.update(kRed, event));
  assert(detector.setThresholds(1000, 300));
  assert(!detector.update(kYellow, event));
  assert(!detector.update({80, 90, 100, 300}, event));
  assert(!detector.update(kRed, event));  // The new enter threshold filters it out.
  assert(!detector.update({490, 390, 60, 1000}, event));
  assert(detector.update({80, 90, 100, 300}, event));
  assert(event.color == BallColor::Yellow);
}

void classifiesCapturedColorsAtPeakClear() {
  BallPassageDetector detector;
  BallPassage event{};
  constexpr RgbcSample empty{18, 17, 10, 45};
  constexpr RgbcSample edge{19, 19, 11, 51};
  const BallPassage expected[] = {
      {BallColor::Red, {29, 20, 12, 62}},
      {BallColor::Blue, {31, 38, 32, 99}},
      {BallColor::Yellow, {42, 39, 19, 99}},
  };
  assert(detector.setThresholds(50, 48));
  assert(!detector.update(empty, event));
  for (const auto& ball : expected) {
    assert(!detector.update(edge, event));
    assert(!detector.update(ball.sample, event));
    assert(!detector.update(edge, event));
    assert(detector.update(empty, event));
    assert(event.color == ball.color);
    assert(event.sample.clear == ball.sample.clear);
    assert(!detector.update(empty, event));
  }

  detector.reset();
  assert(!detector.update({18, 18, 11, 47}, event));
  assert(!detector.update({19, 19, 12, 50}, event));
  assert(detector.update({18, 18, 11, 47}, event));
  assert(event.color == BallColor::Unknown);
}

void calibratedPassesAcceptSeparatedRedVariantsAndRejectAnAmbiguousColor() {
  // Replay the two logged red peaks against a representative empty chute near the Clear gate.
  constexpr RgbcSample empty{60, 43, 25, 137};
  constexpr RgbcSample red[]{ {71, 48, 29, 150}, {95, 55, 34, 188} };
  ColorProfile profile{};
  assert(reflectedColor(red[0], {60, 43, 25}, profile.centers[0]));
  profile.centers[1] = {0.34f, 0.57f, 0.09f};
  profile.centers[2] = {0.23f, 0.26f, 0.51f};
  for (float& radius : profile.radii) radius = 0.025f;
  assert(profile.valid());
  BallPassageDetector detector;
  assert(detector.setThresholds(142, 140));
  detector.setColorProfile(profile);
  BallPassage event{};
  assert(!detector.update(empty, event));
  for (const auto& sample : red) {
    assert(!detector.update(sample, event));
    assert(detector.update(empty, event));
    assert(event.color == BallColor::Red);
  }
  const ColorPoint midpoint{0.445f, 0.41f, 0.145f};
  assert(profile.classify(midpoint) == BallColor::Unknown);
  assert(profile.classify({1.0f, 0.0f, 0.0f}) == BallColor::Unknown);
}

}  // namespace

int main() {
  sameColorBallsCountOnceEach();
  peakColorWinsAndAmbiguousPassagesStillGetOneEvent();
  resetWaitsForAnEmptyChute();
  thresholdsTakeEffectWithoutCountingABallAlreadyInView();
  classifiesCapturedColorsAtPeakClear();
  calibratedPassesAcceptSeparatedRedVariantsAndRejectAnAmbiguousColor();
}
