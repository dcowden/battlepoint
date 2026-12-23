#include "panel_protocol.h"
#include "panel_profile.h"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <fstream>

using namespace ballpoint::panel;

static void testModuleReport() {
  const uint8_t crcExample[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
  assert(crc8(crcExample, sizeof(crcExample)) == 0xF4);
  const Report original{4, 3, {{1, -1024}, {2, 1024}, {3, kUnavailable}}};
  uint8_t bytes[kReportSize];
  encodeReport(original, bytes);
  const uint8_t prefix[] = {0xBC, 1, 4, 3, 1, 0x00, 0xFC, 2, 0x00, 0x04, 3, 0x00, 0x80};
  assert(memcmp(bytes, prefix, sizeof(prefix)) == 0);

  Report parsed{};
  assert(decodeReport(bytes, sizeof(bytes), parsed));
  assert(parsed.moduleId == 4 && parsed.count == 3);
  assert(parsed.values[0].value == -1024 && parsed.values[1].value == 1024);
  assert(parsed.values[2].value == kUnavailable);
  assert(!decodeReport(bytes, sizeof(bytes) - 1, parsed));

  bytes[5] ^= 1;
  assert(!decodeReport(bytes, sizeof(bytes), parsed));
  bytes[5] ^= 1;
  bytes[7] = 1;
  bytes[kReportSize - 1] = crc8(bytes, kReportSize - 1);
  assert(!decodeReport(bytes, sizeof(bytes), parsed));
}

static void testMissingModule() {
  ModuleState module;
  int16_t value = -99;
  assert(!module.read(1, 100, value) && value == -99);
  assert(module.accept({2, 1, {{1, 0}}}, 0xFFFFFFA0));
  assert(module.read(1, 15, value) && value == 0);
  assert(!module.accept({2, 1, {{1, 0}}}, 16));
  assert(!module.read(1, 0x110, value));
  assert(module.expire(0x110));
  assert(!module.expire(0x111));
  assert(module.accept({2, 1, {{1, kUnavailable}}}, 0x111));
  assert(!module.read(1, 0x112, value));
}

static void testInputInterpretation() {
  assert(scalePot(0) == 0 && scalePot(1023) == 1024);
  assert(teamValue(true, false) == -1 && teamValue(false, true) == 1);
  assert(teamValue(false, false) == 0 && teamValue(true, true) == kUnavailable);
  assert(bcdValue(0, 0) == 0 && bcdValue(9, 3) == 93);
  assert(bcdValue(11, 3) == kUnavailable && bcdValue(9, 15) == kUnavailable);
  StableInput state;
  assert(state.update(93, 100) == kUnavailable);
  assert(state.update(0, 110) == kUnavailable);
  assert(state.update(93, 115) == kUnavailable);
  assert(state.update(93, 135) == 93);
  assert(state.update(kUnavailable, 140) == 93);
  assert(state.update(kUnavailable, 160) == kUnavailable);
}

static void testProfileImage(const char* path, InputType type, uint8_t firstPin) {
  std::ifstream file(path, std::ios::binary);
  assert(file.is_open());
  uint8_t bytes[kProfileSize];
  file.read(reinterpret_cast<char*>(bytes), sizeof(bytes));
  assert(file.gcount() == sizeof(bytes) && file.peek() == EOF);
  Profile profile{};
  assert(decodeProfile(bytes, profile));
  assert(profile.moduleId == 4 && profile.address == 0x33 && profile.count == 1);
  assert(profile.inputs[0].type == type && profile.inputs[0].pins[0] == firstPin);

  ++bytes[3];
  assert(!decodeProfile(bytes, profile));
  bytes[6 + 2] = 3;
  bytes[kProfileSize - 1] = crc8(bytes, kProfileSize - 1);
  assert(!decodeProfile(bytes, profile));
  memset(bytes, 0xFF, sizeof(bytes));
  assert(!decodeProfile(bytes, profile));
}

static void testAttiny1624Profile(const char* path, uint8_t count, InputType lastType) {
  std::ifstream file(path, std::ios::binary);
  uint8_t bytes[kProfileSize];
  file.read(reinterpret_cast<char*>(bytes), sizeof(bytes));
  assert(file.gcount() == sizeof(bytes) && file.peek() == EOF);
  Profile profile{};
  assert(decodeProfile(bytes, profile, kAttiny1624Inputs));
  assert(profile.moduleId == 4 && profile.address == 0x33 && profile.count == count);
  assert(profile.inputs[count - 1].type == lastType);
  assert(!decodeProfile(bytes, profile, kAttiny1614Inputs));
  bytes[6 + 2] = 9;  // PB1 is the fixed SDA pin on the 1624.
  bytes[kProfileSize - 1] = crc8(bytes, sizeof(bytes) - 1);
  assert(!decodeProfile(bytes, profile, kAttiny1624Inputs));
}

int main(int argc, char** argv) {
  assert(argc == 4 || argc == 6);
  testModuleReport();
  testMissingModule();
  testInputInterpretation();
  testProfileImage(argv[1], InputType::Pot, 4);
  testProfileImage(argv[2], InputType::TeamSwitch, 4);
  testProfileImage(argv[3], InputType::BcdPair, 8);
  if (argc == 6) {
    testAttiny1624Profile(argv[4], 1, InputType::BcdPair);
    testAttiny1624Profile(argv[5], 3, InputType::BcdScan);
  }
  puts("Ballpoint panel protocol and generated EEPROM profiles passed");
}
