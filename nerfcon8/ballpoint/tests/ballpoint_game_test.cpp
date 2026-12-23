#include "../core/src/ballpoint_game.h"

#include <assert.h>
#include <math.h>

using namespace ballpoint;

void panelSettingsReplaceTheLiveConfiguration() {
  ControlPanel panel({NEUTRAL, 30.0, true, 10});
  BallpointConfig active{RED, 75.0, false, 10};
  BallScoring score;
  applyPanelConfiguration(active, panel.read(), score);
  assert(active.team == NEUTRAL && active.minRpm == 30.0 && active.localSwitchEnabled && active.scoreToWin == 10);

  applyPanelConfiguration(active, panel.read({42, 500, -1}), score);
  assert(active.team == RED && active.minRpm == 75.0 && active.localSwitchEnabled && active.scoreToWin == 42);
  applyPanelConfiguration(active, panel.read({99, 0, 1}), score);
  assert(active.team == BLU && active.minRpm == 30.0 && active.scoreToWin == 99);
  applyPanelConfiguration(active, panel.read({1, 1000, 0}), score);
  assert(active.team == NEUTRAL && active.minRpm == 120.0 && active.scoreToWin == 1);
  assert(panel.read({1, 1024, 0}).minRpm == 120.0);

  applyPanelConfiguration(active, panel.read({21, panel::kUnavailable, panel::kUnavailable}), score);
  assert(active.team == NEUTRAL && active.minRpm == 30.0 && active.scoreToWin == 21);
  applyPanelConfiguration(active, panel.read({panel::kUnavailable, 250, 1}), score);
  assert(active.team == BLU && active.minRpm == 52.5 && active.scoreToWin == 10);
  applyPanelConfiguration(active, panel.read({0, -1, 2}), score);
  assert(active.team == NEUTRAL && active.minRpm == 30.0 && active.scoreToWin == 10);
}

void ballColorsUseTheSelectedTeam() {
  assert(BallScoring::accepts(BLU, COLOR_BLUE));
  assert(!BallScoring::accepts(BLU, COLOR_RED));
  assert(BallScoring::accepts(BLU, COLOR_GREEN));
  assert(BallScoring::accepts(RED, COLOR_RED));
  assert(!BallScoring::accepts(RED, COLOR_BLUE));
  assert(BallScoring::accepts(RED, COLOR_GREEN));
  assert(BallScoring::accepts(NEUTRAL, COLOR_BLUE));
  assert(BallScoring::accepts(NEUTRAL, COLOR_RED));
  assert(!BallScoring::accepts(NEUTRAL, COLOR_GREEN));
  assert(!BallScoring::accepts(NEUTRAL, COLOR_BLACK));
  assert(!BallScoring::accepts(BLU, COLOR_BLACK));
  assert(!BallScoring::accepts(RED, COLOR_BLACK));
  assert(scoringColor(BallColor::Yellow) == COLOR_GREEN);
  assert(scoringColor(BallColor::Unknown) == COLOR_BLUE);
  BallScoring fallback;
  assert(fallback.recordBall(NEUTRAL, scoringColor(BallColor::Unknown)));
  assert(fallback.total() == 1 && fallback.blue() == 1);
  assert(fallback.recordBall(BLU, scoringColor(BallColor::Unknown)));
  assert(!fallback.recordBall(RED, scoringColor(BallColor::Unknown)));
}

void conveyorInterpolatesFromThePotMinimumToFullSpeedAtThree() {
  ConveyorInputs demand(NEUTRAL, true, false);
  demand.addTile(TileState::Unavailable);
  demand.addTile(TileState::Empty);
  demand.addTile(TileState::Empty);
  demand.addTile(TileState::Empty);
  assert(demand.available() == 4 && demand.active() == 0 && demand.targetRpm(70.0) == 0.0);

  const TileState passes[] = {TileState::Red, TileState::Blue, TileState::Red};
  const double expected[] = {0.0, 75.0, 125.0, 175.0, 175.0};
  for (unsigned active = 0; active <= 4; ++active) {
    ConveyorInputs inputs(NEUTRAL, true, active == 4);
    for (unsigned i = 0; i < 3; ++i) inputs.addTile(i < active ? passes[i] : TileState::Empty);
    assert(inputs.available() == 4 && inputs.active() == active);
    assert(inputs.targetRpm(75.0) == expected[active]);
  }

  ConveyorInputs blue(BLU, false, true);
  blue.addTile(TileState::Blue);
  blue.addTile(TileState::Red);
  blue.addTile(TileState::Empty);
  blue.addTile(kMagnetOnly);
  assert(blue.available() == 4 && blue.active() == 1);
  assert(blue.targetRpm(40.0) == 40.0);

  ConveyorInputs red(RED, true, true);
  red.addTile(TileState::Blue);
  red.addTile(TileState::Red);
  assert(red.available() == 3 && red.active() == 2);
  assert(red.targetRpm(120.0) == 147.5);

  ConveyorInputs neutral(NEUTRAL, false, false);
  neutral.addTile(kMagnetOnly);
  assert(neutral.available() == 1 && neutral.active() == 1);
  assert(neutral.targetRpm(30.0) == 30.0);
  assert(neutral.targetRpm(3.0) == 0.0);
  neutral.addTile(TileState::Both);
  assert(neutral.available() == 2 && neutral.active() == 2 && neutral.targetRpm(30.0) == 102.5);

  ConveyorInputs noInputs(RED, false, true);
  assert(noInputs.targetRpm(100.0) == 0.0);
}

void onlyLocalSwitchUsesThePotMinimum() {
  ConveyorInputs pressed(NEUTRAL, true, true);
  ConveyorInputs released(NEUTRAL, true, false);
  assert(pressed.available() == 1 && pressed.active() == 1);
  assert(pressed.targetRpm(30.0) == 30.0);
  assert(pressed.targetRpm(75.0) == 75.0);
  assert(pressed.targetRpm(120.0) == 120.0);
  assert(released.targetRpm(120.0) == 0.0);
}

void bothPadsOnlyActivateNeutralStations() {
  const Team teams[] = {RED, BLU, NEUTRAL};
  for (Team team : teams) {
    ConveyorInputs inputs(team, false, false);
    inputs.addTile(TileState::Both);
    assert(inputs.available() == 1);
    assert(inputs.active() == (team == NEUTRAL ? 1 : 0));
  }
}

void victoryIsReportedOnceAndANewRoundStartsAtZero() {
  BallScoring score;
  assert(!score.recordBall(RED, COLOR_BLUE));
  assert(score.recordBall(RED, COLOR_GREEN));
  assert(!score.updateVictory(0));
  assert(!score.updateVictory(3));
  assert(score.recordBall(BLU, COLOR_BLUE));
  assert(score.total() == 2 && score.updateVictory(1));
  assert(score.won() && !score.updateVictory(2));
  assert(!score.recordBall(BLU, COLOR_BLUE) && score.total() == 2);
  const BallScoring newRound;
  assert(!newRound.won() && newRound.total() == 0);
}

void sustainedBlockageEndsTheGameWithoutAwardingVictory() {
  BallPassageDetector detector;
  BallScoring score;
  BallPassage event{};
  const RgbcSample occupied{48, 26, 16, 83};
  const RgbcSample betweenThresholds{18, 17, 10, 49};
  const RgbcSample empty{18, 17, 10, 48};
  assert(detector.setThresholds(50, 48));
  assert(score.recordBall(RED, COLOR_RED));
  const auto sampleAt = [&](const RgbcSample& sample, uint32_t now) {
    assert(!detector.update(sample, event));  // An obstruction at startup is not a passage.
    return score.updateBlockage(detector.occupied(), now);
  };
  assert(!sampleAt(occupied, 0));
  assert(!sampleAt(betweenThresholds, kChuteBlockageMs - 1));
  assert(sampleAt(betweenThresholds, kChuteBlockageMs));
  assert(score.finished() && score.endReason() == GameEnd::ChuteBlocked && !score.won());
  assert(!sampleAt(empty, kChuteBlockageMs + 10));
  assert(!score.recordBall(RED, COLOR_RED) && score.total() == 1);
  assert(!score.updateVictory(1));
}

void blockageTimerRestartsOnClearAndHandlesUptimeRollover() {
  BallScoring score;
  const uint32_t start = UINT32_MAX - 75;
  assert(!score.updateBlockage(true, start - 100));
  assert(!score.updateBlockage(false, start - 50));
  assert(!score.updateBlockage(true, start));
  assert(!score.updateBlockage(true, start + kChuteBlockageMs - 1));
  score.resetBlockageTimer();  // Monitoring was interrupted.
  const uint32_t restart = start + kChuteBlockageMs;
  assert(!score.updateBlockage(true, restart));
  assert(!score.updateBlockage(true, restart + kChuteBlockageMs - 1));
  assert(score.updateBlockage(true, restart + kChuteBlockageMs));
  assert(!score.updateBlockage(true, restart + kChuteBlockageMs + 100));
}

void teamChangesStartNewRoundsWithoutResettingOnOtherPanelEdits() {
  BallpointConfig active{RED, 100.0, true, 4};
  BallScoring score;
  assert(score.recordBall(RED, COLOR_RED));
  assert(!applyPanelConfiguration(active, {RED, 80.0, true, 2}, score));
  assert(score.total() == 1 && active.scoreToWin == 2 && active.minRpm == 80.0);
  assert(score.recordBall(RED, COLOR_RED));
  assert(score.updateVictory(active.scoreToWin));

  assert(applyPanelConfiguration(active, {BLU, 80.0, true, 2}, score));
  assert(active.team == BLU && score.total() == 0 && score.red() == 0 && score.blue() == 0);
  assert(!score.finished());
  assert(score.recordBall(BLU, COLOR_BLUE));
  assert(!score.updateBlockage(true, 0));
  assert(applyPanelConfiguration(active, {NEUTRAL, 80.0, true, 2}, score));
  assert(!score.updateBlockage(true, kChuteBlockageMs));
  assert(score.updateBlockage(true, 2 * kChuteBlockageMs));
  assert(applyPanelConfiguration(active, {RED, 80.0, true, 2}, score));
  assert(!score.finished() && score.total() == 0 && score.blue() == 0);
}

int main() {
  panelSettingsReplaceTheLiveConfiguration();
  ballColorsUseTheSelectedTeam();
  conveyorInterpolatesFromThePotMinimumToFullSpeedAtThree();
  onlyLocalSwitchUsesThePotMinimum();
  bothPadsOnlyActivateNeutralStations();
  victoryIsReportedOnceAndANewRoundStartsAtZero();
  sustainedBlockageEndsTheGameWithoutAwardingVictory();
  blockageTimerRestartsOnClearAndHandlesUptimeRollover();
  teamChangesStartNewRoundsWithoutResettingOnOtherPanelEdits();
}
