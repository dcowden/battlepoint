#include "../core/src/bench/game_stack_light.h"

#include <assert.h>

using namespace ballpoint;

void assertPixels(const CRGB* pixels, int foregroundPixels, CRGB foreground, CRGB background) {
  for (int fromBottom = 0; fromBottom < GameStackLight::kPixelCount; ++fromBottom) {
    const int index = GameStackLight::kPixelCount - 1 - fromBottom;
    assert(pixels[index] == (fromBottom < foregroundPixels ? foreground : background));
  }
}

void teamMeterDisplaysProgressToTheLiveTarget() {
  CRGB pixels[GameStackLight::kPixelCount]{};
  GameStackLight display(pixels);
  BallpointConfig config{RED, 100.0, true, 4};
  BallScoring score;
  assert(display.update(config, score, 0));
  assertPixels(pixels, 0, CRGB::Red, CRGB::Black);
  assert(!display.update(config, score, 1));

  assert(score.recordBall(RED, COLOR_GREEN));
  assert(display.update(config, score, 2));
  assertPixels(pixels, 2, CRGB(160, 0, 0), CRGB::Black);

  config.team = BLU;
  config.scoreToWin = 2;
  assert(display.update(config, score, 3));
  assertPixels(pixels, 5, CRGB(0, 0, 160), CRGB::Black);
}

void neutralMeterDisplaysTheRatioOfAcceptedRedAndBlueBalls() {
  CRGB pixels[GameStackLight::kPixelCount]{};
  GameStackLight display(pixels);
  const BallpointConfig config{NEUTRAL, 100.0, true, 10};
  BallScoring score;
  const CRGB red(160, 0, 0);
  const CRGB blue(0, 0, 160);
  assert(display.update(config, score, 0));
  assertPixels(pixels, 5, blue, red);

  assert(score.recordBall(NEUTRAL, COLOR_RED));
  assert(display.update(config, score, 1));
  assertPixels(pixels, 0, blue, red);

  assert(score.recordBall(NEUTRAL, COLOR_BLUE));
  assert(score.recordBall(NEUTRAL, COLOR_BLUE));
  assert(score.recordBall(NEUTRAL, COLOR_BLUE));
  assert(score.recordBall(NEUTRAL, COLOR_RED));
  assert(!score.recordBall(NEUTRAL, COLOR_GREEN));
  assert(display.update(config, score, 2));
  assertPixels(pixels, 6, blue, red);
}

void victoryFlashesTheEntireStackInTheWinnersColorForTwentySeconds() {
  CRGB pixels[GameStackLight::kPixelCount]{};
  GameStackLight display(pixels);
  const BallpointConfig config{NEUTRAL, 100.0, true, 3};
  BallScoring score;
  assert(score.recordBall(NEUTRAL, COLOR_BLUE));
  assert(score.recordBall(NEUTRAL, COLOR_RED));
  assert(score.recordBall(NEUTRAL, COLOR_BLUE));
  assert(score.updateVictory(config.scoreToWin));
  const uint32_t start = UINT32_MAX - 400;
  display.startVictory(score.winner(config.team), start);
  assert(display.update(config, score, start));
  assertPixels(pixels, 10, CRGB(0, 0, 160), CRGB::Black);
  assert(!display.update(config, score, start + 332));
  assert(display.update(config, score, start + 333));
  assertPixels(pixels, 0, CRGB::Black, CRGB::Black);
  assert(!display.update(config, score, start + 665));
  assert(display.update(config, score, start + 666));
  assertPixels(pixels, 10, CRGB(0, 0, 160), CRGB::Black);

  assert(!display.victoryDanceFinished(start + 19999));
  assert(display.victoryDanceFinished(start + 20000));
  display.update(config, score, start + 20000);
  assertPixels(pixels, 10, CRGB(0, 0, 160), CRGB::Black);
  assert(!display.update(config, score, start + 25000));
}

void kothTiesFavorTheLastScoreAndFixedTeamWinsUseTeamColor() {
  BallScoring tied;
  assert(tied.recordBall(NEUTRAL, COLOR_BLUE));
  assert(tied.recordBall(NEUTRAL, COLOR_RED));
  assert(tied.updateVictory(2));
  assert(tied.winner(NEUTRAL) == RED);

  BallScoring green;
  assert(green.recordBall(BLU, COLOR_GREEN));
  assert(green.updateVictory(1));
  assert(green.winner(BLU) == BLU);
}

void ballFlashesEveryPixelTwiceThenShowsTheUpdatedMeter() {
  CRGB pixels[GameStackLight::kPixelCount]{};
  GameStackLight display(pixels);
  const BallpointConfig config{RED, 100.0, true, 4};
  BallScoring score;
  const CRGB black = CRGB::Black;
  const uint32_t start = UINT32_MAX - 150;
  assert(score.recordBall(RED, COLOR_RED));
  assert(display.update(config, score, start - 1));
  display.flashBall(CRGB::Green, start);
  assert(score.recordBall(RED, COLOR_GREEN));
  assert(display.update(config, score, start));
  assertPixels(pixels, 0, black, black);
  assert(!display.update(config, score, start + 99));
  assert(display.update(config, score, start + 100));
  assertPixels(pixels, 10, CRGB(0, 80, 0), black);
  assert(!display.update(config, score, start + 199));
  assert(display.update(config, score, start + 200));
  assertPixels(pixels, 0, black, black);
  assert(!display.update(config, score, start + 299));
  assert(display.update(config, score, start + 300));
  assertPixels(pixels, 10, CRGB(0, 80, 0), black);
  assert(!display.update(config, score, start + 399));
  assert(display.update(config, score, start + 400));
  assertPixels(pixels, 5, CRGB(160, 0, 0), black);
}

void queuedBallsFinishFlashingBeforeVictoryAndTeamResetClearsEffects() {
  CRGB pixels[GameStackLight::kPixelCount]{};
  GameStackLight display(pixels);
  BallpointConfig config{RED, 100.0, true, 2};
  BallScoring score;
  const CRGB black = CRGB::Black;
  display.flashBall(CRGB::Green, 0);
  assert(score.recordBall(RED, COLOR_GREEN));
  assert(display.update(config, score, 0));
  display.flashBall(CRGB::Red, 50);
  assert(score.recordBall(RED, COLOR_RED));
  assert(score.updateVictory(config.scoreToWin));
  display.startVictory(score.winner(config.team), 50);
  assert(display.update(config, score, 100));
  assertPixels(pixels, 10, CRGB(0, 80, 0), black);
  assert(display.update(config, score, 400));
  assertPixels(pixels, 0, black, black);
  assert(display.update(config, score, 500));
  assertPixels(pixels, 10, CRGB(160, 0, 0), black);
  assert(display.update(config, score, 800));
  assertPixels(pixels, 10, CRGB(160, 0, 0), black);
  assert(!display.victoryDanceFinished(20050));
  assert(!display.update(config, score, 1132));
  assert(display.update(config, score, 1133));
  assertPixels(pixels, 0, black, black);

  assert(applyPanelConfiguration(config, {NEUTRAL, 100.0, true, 2}, score));
  display.reset();
  assert(display.update(config, score, 1801));
  assertPixels(pixels, 5, CRGB(0, 0, 160), CRGB(160, 0, 0));
  display.flashBall(CRGB::Green, 1900);
  assert(display.update(config, score, 2000));
  display.flashBall(CRGB::Red, 2010);
  assert(applyPanelConfiguration(config, {BLU, 100.0, true, 2}, score));
  display.reset();
  assert(display.update(config, score, 2010));
  assertPixels(pixels, 0, black, black);
  assert(!display.update(config, score, 2300));
}

int main() {
  teamMeterDisplaysProgressToTheLiveTarget();
  neutralMeterDisplaysTheRatioOfAcceptedRedAndBlueBalls();
  victoryFlashesTheEntireStackInTheWinnersColorForTwentySeconds();
  kothTiesFavorTheLastScoreAndFixedTeamWinsUseTeamColor();
  ballFlashesEveryPixelTwiceThenShowsTheUpdatedMeter();
  queuedBallsFinishFlashingBeforeVictoryAndTeamResetClearsEffects();
}
