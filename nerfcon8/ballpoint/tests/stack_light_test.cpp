#include "../core/src/bench/stack_light.h"

#include <assert.h>
#include <initializer_list>

using namespace ballpoint;

int main() {
  StackLightSettings settings;
  assert(settings.color == StackLightColor::Off && settings.brightness == 160);
  assert(parseStackLightArgs("", settings));
  assert(parseStackLightArgs("RED 255", settings));
  assert(settings.color == StackLightColor::Red && settings.brightness == 255);
  assert(parseStackLightArgs("BLUE", settings));
  assert(settings.color == StackLightColor::Blue && settings.brightness == 255);
  assert(parseStackLightArgs("GREEN 32", settings));
  assert(settings.color == StackLightColor::Green && settings.brightness == 32);
  assert(parseStackLightArgs("YELLOW 0", settings));
  assert(settings.color == StackLightColor::Yellow && settings.brightness == 0);
  assert(parseStackLightArgs("BRIGHTNESS 128", settings));
  assert(settings.color == StackLightColor::Yellow && settings.brightness == 128);
  for (const char* invalid : {"RED -1", "RED 256", "RED 20 MORE", "RED 20.5", "PURPLE",
                              "OFF 20", "BRIGHTNESS", "BRIGHTNESS255", "GREEN 4294967296"}) {
    assert(!parseStackLightArgs(invalid, settings));
    assert(settings.color == StackLightColor::Yellow && settings.brightness == 128);
  }
  assert(parseStackLightArgs("OFF", settings));
  assert(settings.color == StackLightColor::Off && settings.brightness == 128);
  assert(parseStackLightArgs("RED", settings));
  assert(settings.color == StackLightColor::Red && settings.brightness == 128);
}
