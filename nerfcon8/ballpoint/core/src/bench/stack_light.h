#pragma once

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace ballpoint {

constexpr uint8_t kStackLightPixelCount = 10;
constexpr uint8_t kStackLightBrightness = 160;

enum class StackLightColor : uint32_t {
  Off = 0x000000,
  Red = 0xff0000,
  Blue = 0x0000ff,
  Yellow = 0xffff00,
  Green = 0x00ff00,
};

struct StackLightSettings {
  StackLightColor color = StackLightColor::Off;
  uint8_t brightness = kStackLightBrightness;
};

struct NamedStackLightColor {
  const char* name;
  StackLightColor color;
};

constexpr NamedStackLightColor kStackLightColors[] = {
    {"RED", StackLightColor::Red}, {"BLUE", StackLightColor::Blue},
    {"YELLOW", StackLightColor::Yellow}, {"GREEN", StackLightColor::Green},
};

inline const char* stackLightColorName(StackLightColor color) {
  for (const auto& entry : kStackLightColors) {
    if (color == entry.color) return entry.name;
  }
  return "OFF";
}

inline bool parseStackLightArgs(const char* args, StackLightSettings& settings) {
  char command[16], value[16], extra;
  const int fields = sscanf(args, "%15s %15s %c", command, value, &extra);
  if (fields == EOF) return true;  // Bare STACK requests the current settings.
  if (fields == 3) return false;
  if (fields == 1 && strcmp(command, "OFF") == 0) {
    settings.color = StackLightColor::Off;
    return true;
  }

  StackLightSettings next = settings;
  if (strcmp(command, "BRIGHTNESS") == 0) {
    if (fields != 2) return false;
  } else {
    auto entry = kStackLightColors;
    const auto end = kStackLightColors + sizeof(kStackLightColors) / sizeof(kStackLightColors[0]);
    while (entry != end && strcmp(command, entry->name) != 0) ++entry;
    if (entry == end) return false;
    next.color = entry->color;
  }
  if (fields == 2) {
    if (value[0] < '0' || value[0] > '9') return false;
    char* end;
    const unsigned long brightness = strtoul(value, &end, 10);
    if (*end || brightness > UINT8_MAX) return false;
    next.brightness = uint8_t(brightness);
  }
  settings = next;
  return true;
}

}  // namespace ballpoint
