#include <assert.h>

#include "../rollsign/src/motion.h"

using namespace rollsign;

namespace {

struct Belt {
  Motion motion{8};
  uint32_t now = 0;
  Sensors sensors{};

  void tick(uint32_t elapsed = 1) {
    now += elapsed;
    motion.update(now, sensors);
    sensors.pitchEntered = false;
    sensors.indexEntered = false;
  }

  void index() {
    sensors.pitchActive = false;
    sensors.indexEntered = true;
    tick();
  }

  void pitch() {
    sensors.pitchActive = true;
    sensors.pitchEntered = true;
    tick();
  }

  void home() {
    assert(motion.home(now, false) == Result::Ok);
    assert(motion.state() == State::SeekLimit);
    assert(motion.direction() == Direction::Reverse);
    sensors.homeActive = true;
    tick();
    assert(motion.state() == State::Turning);
    tick(100);
    assert(motion.direction() == Direction::Forward);
    assert(motion.state() == State::LeaveLimit);
    sensors.homeActive = false;
    tick();
    pitch();
    index();
    index();
    pitch();
    assert(motion.state() == State::Holding);
    assert(motion.position() == 0 && motion.screen() == 0);
  }
};

void reverseScreenFindsTheSamePositionAsForward() {
  Belt belt;
  belt.home();
  assert(belt.motion.go(belt.now, Target::Screen, 2) == Result::Ok);
  belt.pitch();                        // position 1
  belt.index(); belt.pitch();          // position 2, screen 1
  belt.pitch();                        // position 3
  belt.pitch();                        // position 4
  belt.index(); belt.pitch();          // position 5, screen 2
  assert(belt.motion.state() == State::Holding);
  assert(belt.motion.position() == 5 && belt.motion.screen() == 2);

  assert(belt.motion.go(belt.now, Target::Screen, 1) == Result::Ok);
  assert(belt.motion.direction() == Direction::Reverse);
  belt.index(); belt.pitch();          // leave screen 2 for position 4
  belt.pitch();                        // position 3
  belt.pitch();                        // position 2
  assert(belt.motion.state() == State::Moving);
  belt.index(); belt.pitch();          // identify screen 1 and stop at position 1
  assert(belt.motion.state() == State::Turning);
  belt.tick(100);
  assert(belt.motion.direction() == Direction::Forward);
  belt.index(); belt.pitch();          // approach screen 1 at position 2
  assert(belt.motion.state() == State::Holding);
  assert(belt.motion.position() == 2 && belt.motion.screen() == 1);

  assert(belt.motion.go(belt.now, Target::Position, 0) == Result::Ok);
  belt.index(); belt.pitch();
  belt.pitch();
  assert(belt.motion.state() == State::Holding);
  assert(belt.motion.position() == 0 && belt.motion.screen() == 0);
}

void homeRequiresACompleteDoubleMark() {
  Belt belt;
  belt.sensors.homeActive = true;
  assert(belt.motion.home(0, true) == Result::Ok);
  assert(belt.motion.direction() == Direction::Forward);
  belt.sensors.homeActive = false;
  belt.tick();
  belt.index(); belt.pitch();  // partial pitch interval upon leaving the limit
  belt.index(); belt.pitch();  // first complete interval contains a single mark
  assert(belt.motion.state() == State::Fault);
  assert(belt.motion.fault() == Fault::HomeMark);
  assert(belt.motion.position() == -1);
}

void motionIsBoundedAndAnAbortRequiresHoming() {
  Belt belt;
  assert(Motion(0).home(0, true) == Result::Unconfigured);
  assert(belt.motion.go(0, Target::Position, 1) == Result::NeedHome);
  belt.home();
  assert(belt.motion.go(belt.now, Target::Position, 9) == Result::Range);
  assert(belt.motion.go(belt.now, Target::Position, 1) == Result::Ok);
  assert(belt.motion.home(belt.now, false) == Result::Busy);
  belt.motion.stop();
  assert(belt.motion.state() == State::Unhomed);
  assert(belt.motion.go(belt.now, Target::Position, 1) == Result::NeedHome);

  belt.home();
  assert(belt.motion.go(belt.now, Target::Screen, 1) == Result::Ok);
  for (int i = 0; i < 8; ++i) belt.pitch();
  assert(belt.motion.state() == State::Fault);
  assert(belt.motion.fault() == Fault::ScreenMissing);
}

void lostMotionAndUnexpectedLimitDisarmTheController() {
  Belt stalled;
  stalled.home();
  assert(stalled.motion.go(stalled.now, Target::Position, 3) == Result::Ok);
  stalled.tick(5000);
  assert(stalled.motion.fault() == Fault::Stall);

  Belt limit;
  limit.home();
  limit.sensors.homeActive = true;
  limit.tick();
  assert(limit.motion.fault() == Fault::UnexpectedLimit);

  Belt drift;
  drift.home();
  drift.sensors.pitchActive = false;
  drift.tick();
  assert(drift.motion.fault() == Fault::Drift);
}

void aStuckHomeSensorDoesNotAllowAnUnboundedForwardMove() {
  Belt belt;
  belt.sensors.homeActive = true;
  assert(belt.motion.home(0, true) == Result::Ok);
  for (int i = 0; i < 4; ++i) belt.pitch();
  assert(belt.motion.state() == State::Fault);
  assert(belt.motion.fault() == Fault::LimitStuck);
}

}  // namespace

int main() {
  reverseScreenFindsTheSamePositionAsForward();
  homeRequiresACompleteDoubleMark();
  motionIsBoundedAndAnAbortRequiresHoming();
  lostMotionAndUnexpectedLimitDisarmTheController();
  aStuckHomeSensorDoesNotAllowAnUnboundedForwardMove();
}
