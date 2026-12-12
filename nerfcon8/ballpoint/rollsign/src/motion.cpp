#include "motion.h"

#include "rollsign_config.h"

namespace rollsign {

bool Motion::busy() const {
  return state_ == State::SeekLimit || state_ == State::LeaveLimit || state_ == State::FindHome ||
         state_ == State::Moving || state_ == State::Turning;
}

Result Motion::home(uint32_t now, bool homeActive) {
  if (busy()) return Result::Busy;
  if (lastPosition_ <= 0) return Result::Unconfigured;

  stop();
  commandStarted_ = lastPitch_ = now;
  direction_ = homeActive ? Direction::Forward : Direction::Reverse;
  state_ = homeActive ? State::LeaveLimit : State::SeekLimit;
  return Result::Ok;
}

Result Motion::go(uint32_t now, Target target, int16_t ordinal) {
  if (busy()) return Result::Busy;
  if (state_ != State::Holding) return Result::NeedHome;
  if (ordinal < 0 || ordinal > lastPosition_) return Result::Range;

  // Screen zero has a known pitch position even when approached backwards.
  if (target == Target::Screen && ordinal == 0) target = Target::Position;
  if (target == Target::Position && ordinal == position_) return Result::Ok;
  if (target == Target::Screen && ordinal == screen_ && atScreen_) return Result::Ok;

  const bool forward = ordinal > (target == Target::Position ? position_ : screen_);
  direction_ = forward ? Direction::Forward : Direction::Reverse;
  target_ = target;
  ordinal_ = ordinal;
  commandStarted_ = lastPitch_ = now;
  state_ = State::Moving;
  return Result::Ok;
}

void Motion::stop() {
  state_ = State::Unhomed;
  fault_ = Fault::None;
  position_ = screen_ = -1;
  marks_ = 0;
  phasePitches_ = 0;
  pitchLocked_ = false;
  atScreen_ = false;
}

void Motion::fail(Fault fault) {
  stop();
  fault_ = fault;
  state_ = State::Fault;
}

void Motion::turnForward(uint32_t now, State next) {
  turnStarted_ = now;
  afterTurn_ = next;
  state_ = State::Turning;
}

void Motion::findHome(const Sensors& sensors) {
  if (!sensors.pitchEntered) return;
  if (!pitchLocked_) {
    // Only use complete pitch intervals once the home limit has cleared.
    pitchLocked_ = true;
    marks_ = 0;
    return;
  }

  if (marks_ == 2 && !sensors.indexActive) {
    position_ = screen_ = 0;
    marks_ = 0;
    atScreen_ = true;
    state_ = State::Holding;
  } else if (marks_ != 0 || sensors.indexActive || ++phasePitches_ >= kHomeSearchPitches) {
    fail(Fault::HomeMark);
  }
}

void Motion::trackTravel(uint32_t now, const Sensors& sensors) {
  if (!sensors.pitchEntered) return;
  if (marks_ > 1 || sensors.indexActive) {
    fail(Fault::Index);
    return;
  }

  const bool marked = marks_ == 1;
  marks_ = 0;
  if (direction_ == Direction::Forward) {
    ++position_;
    if (marked) ++screen_;
    atScreen_ = marked;
  } else {
    --position_;
    // In reverse the index just passed belongs to the position we left.
    const bool turnAtTarget = marked && target_ == Target::Screen && screen_ == ordinal_;
    if (marked) --screen_;
    if (screen_ < 0 || (position_ == 0 && screen_ != 0)) {
      fail(Fault::Index);
      return;
    }
    atScreen_ = position_ == 0;
    if (turnAtTarget) {
      turnForward(now, State::Moving);
      return;
    }
  }

  if ((target_ == Target::Position && position_ == ordinal_) ||
      (target_ == Target::Screen && atScreen_ && screen_ == ordinal_)) {
    state_ = State::Holding;
  } else if (position_ <= 0 || position_ >= lastPosition_) {
    fail(Fault::ScreenMissing);
  }
}

void Motion::update(uint32_t now, const Sensors& sensors) {
  if (state_ == State::Unhomed || state_ == State::Fault) return;
  const bool turnAtLimit = state_ == State::Turning && afterTurn_ == State::LeaveLimit;
  if (sensors.homeActive && state_ != State::SeekLimit && state_ != State::LeaveLimit && !turnAtLimit) {
    fail(Fault::UnexpectedLimit);
    return;
  }

  if (state_ == State::Holding) {
    if (!sensors.pitchActive || sensors.pitchEntered) fail(Fault::Drift);
    return;
  }
  if (now - commandStarted_ >= kTravelTimeoutMs) {
    fail(Fault::Timeout);
    return;
  }
  if (state_ == State::Turning) {
    if (!turnAtLimit && (!sensors.pitchActive || sensors.pitchEntered)) {
      fail(Fault::Drift);
    } else if (now - turnStarted_ >= kReversalMs) {
      direction_ = Direction::Forward;
      lastPitch_ = now;
      state_ = afterTurn_;
    }
    return;
  }
  if (state_ == State::SeekLimit && sensors.homeActive) {
    turnForward(now, State::LeaveLimit);
    return;
  }
  if (state_ == State::LeaveLimit) {
    if (!sensors.homeActive) {
      state_ = State::FindHome;
      phasePitches_ = 0;
      lastPitch_ = now;
      return;
    }
    if (sensors.pitchEntered && ++phasePitches_ >= kLimitExitPitches) {
      fail(Fault::LimitStuck);
      return;
    }
  }

  if (sensors.pitchEntered) lastPitch_ = now;
  if (now - lastPitch_ >= kStallMs) {
    fail(Fault::Stall);
    return;
  }
  if (sensors.indexEntered && marks_ < 3 && (state_ == State::Moving || state_ == State::FindHome)) ++marks_;
  if (state_ == State::FindHome) findHome(sensors);
  if (state_ == State::Moving) trackTravel(now, sensors);
}

}  // namespace rollsign
