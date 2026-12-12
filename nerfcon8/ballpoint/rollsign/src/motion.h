#pragma once

#include <stdint.h>

namespace rollsign {

enum class State : uint8_t {
  Unhomed, SeekLimit, LeaveLimit, FindHome, Moving, Turning, Holding, Fault
};
enum class Direction : uint8_t { Forward, Reverse };
enum class Target : uint8_t { Position, Screen };
enum class Result : uint8_t { Ok, Busy, NeedHome, Range, Unconfigured };
enum class Fault : uint8_t { None, Stall, Timeout, UnexpectedLimit, LimitStuck, HomeMark, Index, ScreenMissing, Drift };

struct Sensors {
  bool homeActive;
  bool pitchActive;
  bool pitchEntered;
  bool indexActive;
  bool indexEntered;
};

class Motion {
 public:
  explicit Motion(int16_t lastPosition) : lastPosition_(lastPosition) {}

  Result home(uint32_t now, bool homeActive);
  Result go(uint32_t now, Target target, int16_t ordinal);
  void stop();
  void update(uint32_t now, const Sensors& sensors);

  State state() const { return state_; }
  Direction direction() const { return direction_; }
  int16_t position() const { return position_; }
  int16_t screen() const { return screen_; }
  Fault fault() const { return fault_; }

 private:
  bool busy() const;
  void fail(Fault fault);
  void turnForward(uint32_t now, State next);
  void findHome(const Sensors& sensors);
  void trackTravel(uint32_t now, const Sensors& sensors);

  const int16_t lastPosition_;
  State state_ = State::Unhomed;
  State afterTurn_ = State::Unhomed;
  Direction direction_ = Direction::Forward;
  Fault fault_ = Fault::None;
  Target target_ = Target::Position;
  int16_t ordinal_ = 0;
  int16_t position_ = -1;
  int16_t screen_ = -1;
  uint32_t commandStarted_ = 0;
  uint32_t turnStarted_ = 0;
  uint32_t lastPitch_ = 0;
  uint8_t marks_ = 0;
  uint8_t phasePitches_ = 0;
  bool pitchLocked_ = false;
  bool atScreen_ = false;
};

}  // namespace rollsign
