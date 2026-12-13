#include "../core/src/ballpoint_game.h"

#include <assert.h>
#include <math.h>

using namespace ballpoint;

void panelSettingsReplaceTheLiveConfiguration() {
  ControlPanel panel({BLU, 100.0, true, 20});
  BallpointConfig active{RED, 75.0, false, 10};
  applyPanelConfiguration(active, panel.read());
  assert(active.team == BLU && active.maxRpm == 100.0 && active.localSwitchEnabled && active.scoreToWin == 20);
  panel.setMaxRpm(125.0);
  applyPanelConfiguration(active, panel.read());
  assert(active.maxRpm == 125.0 && active.team == BLU && active.scoreToWin == 20);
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
  assert(scoringColor(BallColor::Unknown) == COLOR_BLACK);
}

void conveyorInterpolatesBetweenTheMinimumAndPotMaximum() {
  ConveyorInputs demand(NEUTRAL, true, false);
  demand.addTile(TileState::Unavailable);
  demand.addTile(TileState::Empty);
  demand.addTile(TileState::Empty);
  demand.addTile(TileState::Empty);
  assert(demand.available() == 4 && demand.active() == 0 && demand.targetRpm(100.0) == 0.0);

  const TileState passes[] = {TileState::Red, TileState::Blue, TileState::Red};
  const double expected[] = {0.0, 30.0, 53.3333, 76.6667, 100.0};
  for (unsigned active = 0; active <= 4; ++active) {
    ConveyorInputs inputs(NEUTRAL, true, active == 4);
    for (unsigned i = 0; i < 3; ++i) inputs.addTile(i < active ? passes[i] : TileState::Empty);
    assert(inputs.available() == 4 && inputs.active() == active);
    assert(fabs(inputs.targetRpm(100.0) - expected[active]) < 0.001);
  }

  ConveyorInputs blue(BLU, false, true);
  blue.addTile(TileState::Blue);
  blue.addTile(TileState::Red);
  blue.addTile(TileState::Empty);
  blue.addTile(kMagnetOnly);
  assert(blue.available() == 4 && blue.active() == 1);
  assert(blue.targetRpm(30.0) == 30.0);

  ConveyorInputs red(RED, true, true);
  red.addTile(TileState::Blue);
  red.addTile(TileState::Red);
  assert(red.available() == 3 && red.active() == 2);
  assert(red.targetRpm(120.0) == 75.0);

  ConveyorInputs neutral(NEUTRAL, false, false);
  neutral.addTile(kMagnetOnly);
  assert(neutral.available() == 1 && neutral.active() == 1);
  assert(neutral.targetRpm(100.0) == 30.0);
  assert(neutral.targetRpm(3.0) == 0.0);
  neutral.addTile(TileState::Both);
  assert(neutral.available() == 2 && neutral.active() == 2 && neutral.targetRpm(100.0) == 100.0);

  ConveyorInputs noInputs(RED, false, true);
  assert(noInputs.targetRpm(100.0) == 0.0);
}

void onlyLocalSwitchUsesTheOperatingFloor() {
  ConveyorInputs pressed(NEUTRAL, true, true);
  ConveyorInputs released(NEUTRAL, true, false);
  assert(pressed.available() == 1 && pressed.active() == 1);
  assert(pressed.targetRpm(30.0) == 30.0);
  assert(pressed.targetRpm(100.0) == 30.0);
  assert(pressed.targetRpm(175.0) == 30.0);
  assert(released.targetRpm(175.0) == 0.0);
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

int main() {
  panelSettingsReplaceTheLiveConfiguration();
  ballColorsUseTheSelectedTeam();
  conveyorInterpolatesBetweenTheMinimumAndPotMaximum();
  onlyLocalSwitchUsesTheOperatingFloor();
  bothPadsOnlyActivateNeutralStations();
  victoryIsReportedOnceAndANewRoundStartsAtZero();
}
