#include "../core/src/bench/quick_status.h"

#include <assert.h>

using ballpoint::QuickStatus;

int main() {
  QuickStatus status;
  assert(!status.press(0));
  assert(!status.poll(399));
  assert(status.poll(400));
  assert(!status.poll(1400));

  assert(!status.press(1500));
  assert(status.press(1650));  // QQ starts streaming and prints the first row.
  assert(!status.poll(2649));
  assert(status.poll(2650));
  assert(!status.poll(2651));
  assert(!status.press(2680));
  assert(!status.press(2840));  // QQ stops without printing another row.
  assert(!status.poll(4000));

  assert(!status.press(4100));
  assert(status.finish(4101));  // Enter or another command ends the tap window.
  assert(!status.poll(4600));

  assert(!status.press(4700));
  assert(status.press(5100));  // A late second tap is a separate Q.
  assert(status.poll(5500));
  assert(!status.poll(6500));

  QuickStatus wrapped;
  assert(!wrapped.press(UINT32_MAX - 10));
  assert(wrapped.press(20));
  assert(!wrapped.poll(1019));
  assert(wrapped.poll(1020));
}
