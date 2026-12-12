#include <assert.h>
#include <math.h>

#include "../core/src/conveyor_speed.h"

using ballpoint::conveyorDutyForPot;

int main() {
  assert(conveyorDutyForPot(0, 0, 4095, 0.25f) == 0.25f);
  assert(conveyorDutyForPot(4095, 0, 4095, 0.25f) == 1.0f);
  assert(fabsf(conveyorDutyForPot(2048, 0, 4095, 0.25f) - 0.625f) < 0.001f);

  assert(conveyorDutyForPot(50, 100, 3900, 0.40f) == 0.40f);
  assert(conveyorDutyForPot(4000, 100, 3900, 0.40f) == 1.0f);
  assert(fabsf(conveyorDutyForPot(2000, 100, 3900, 0.40f) - 0.70f) < 0.001f);
}
