#include <assert.h>

#include "../core/src/bench/switch_proximity.h"

using namespace ballpoint;

namespace {

bool pin27Pressed = false;
bool pin26Pressed = false;

bool isPressed(uint8_t pin) {
  assert(pin == 27 || pin == 26);
  return pin == 27 ? pin27Pressed : pin26Pressed;
}

class TestTileProximity final : public Proximity {
 public:
  TeamCounts counts{};
  TeamCounts poll(uint32_t) override { return counts; }
};

void switchRequiresStablePressAndStopsOnRelease() {
  SwitchProximity input(27, Team::Red, isPressed);
  assert(!input.poll(0).occupied());
  pin27Pressed = true;
  assert(!input.poll(1).occupied());
  assert(!input.poll(20).occupied());
  const TeamCounts held = input.poll(21);
  assert(held.red == 1 && held.blue == 0);
  assert(input.poll(400).red == 1);

  pin27Pressed = false;
  assert(!input.poll(401).occupied());
  pin27Pressed = true;
  assert(!input.poll(402).occupied());  // Contact bounce after release.
  pin27Pressed = false;
  assert(!input.poll(403).occupied());
}

void switchAndTileCountsCombineByTeam() {
  SwitchProximity red(27, Team::Red, isPressed);
  SwitchProximity blue(26, Team::Blue, isPressed);
  TestTileProximity tiles;
  Proximity* const sources[]{&red, &blue, &tiles};
  CombinedProximity input(sources);
  tiles.counts = {3, 2};
  pin27Pressed = pin26Pressed = true;

  const TeamCounts starting = input.poll(10);
  assert(starting.red == 3 && starting.blue == 2);
  const TeamCounts combined = input.poll(30);
  assert(combined.red == 4 && combined.blue == 3);
  const TeamCounts stillHeld = input.poll(40);
  assert(stillHeld.red == 4 && stillHeld.blue == 3);

  pin27Pressed = false;
  tiles.counts = {};
  const TeamCounts blueOnly = input.poll(41);
  assert(blueOnly.red == 0 && blueOnly.blue == 1);
  pin26Pressed = false;
  assert(!input.poll(42).occupied());
}

}  // namespace

int main() {
  switchRequiresStablePressAndStopsOnRelease();
  switchAndTileCountsCombineByTeam();
}
