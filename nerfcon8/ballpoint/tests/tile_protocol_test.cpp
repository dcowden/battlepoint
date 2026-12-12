#include "tile_protocol.h"

#include <cassert>
#include <cstdio>
#include <cstring>

using namespace ballpoint;

static void testRadioWireFormat() {
  const TileReport input{TileState::Red, 7, "PLR-02", 321};
  RadioPayload payload{};
  assert(encodeRadio(input, payload));
  const char expected[kRadioPayloadSize] = "BP1,R,CS-07,PLR-02,321";
  assert(memcmp(payload.bytes, expected, sizeof(expected)) == 0);

  TileReport output{};
  assert(decodeRadio(payload, output));
  assert(output.state == TileState::Red && output.tile == 7);
  assert(strcmp(output.player, "PLR-02") == 0 && output.strength == 321);

  payload.bytes[sizeof(payload.bytes) - 1] = 'X';
  assert(!decodeRadio(payload, output));
  memset(payload.bytes, 'X', sizeof(payload.bytes));
  assert(!decodeRadio(payload, output));
}

static void testSerialWireFormat() {
  const TileReport input{TileState::Blue, 1, "PT-UNK", 9999};
  char line[kUartBufferSize];
  assert(encodeUart(input, -72, line) == strlen("BP1,B,CS-01,PT-UNK,9999,-72\n"));
  assert(strcmp(line, "BP1,B,CS-01,PT-UNK,9999,-72\n") == 0);

  UartReport output{};
  assert(decodeUart("BP1,U,CS-01,PT-UNK,0,0", output));
  assert(output.tile.state == TileState::Unavailable && output.rssi == 0);
  assert(decodeUart("BP1,N,CS-99,PT-UNK,0,-127", output));
  assert(output.tile.tile == 99 && output.rssi == -127);
  assert(!decodeUart("BP2,R,CS-01,PT-UNK,0,-72", output));
  assert(!decodeUart("BP1,R,CS-00,PT-UNK,0,-72", output));
  assert(!decodeUart("BP1,R,CS-01,PT-UNK,,0", output));
  assert(!decodeUart("BP1,R,CS-01,PT-UNK,10000,-72", output));
  assert(!decodeUart("BP1,R,CS-01,ABCD12345,1,-72", output));
  assert(!decodeUart("BP1,R,CS-01,PT-UNK,1,-128", output));
  assert(!decodeUart("BP1,R,CS-01,PT-UNK,1,-72,0", output));
}

static void testBufferedResynchronization() {
  UartLineReader reader;
  UartReport output{};
  for (const char byte : "BP1,B,CS-01,PT-UNK,500,-72") {
    if (byte != '\0') assert(!reader.push(byte, output));
  }
  assert(!reader.push('\r', output));
  assert(reader.push('\n', output));
  assert(output.tile.state == TileState::Blue && output.tile.strength == 500);

  for (size_t i = 0; i < 100; ++i) assert(!reader.push('X', output));
  for (const char byte : "BP1,R,CS-01,PT-UNK,500,-72\n") {
    if (byte != '\0') assert(!reader.push(byte, output));
  }
  for (const char byte : "BP1,N,CS-01,PT-UNK,0,-70") {
    if (byte != '\0') assert(!reader.push(byte, output));
  }
  assert(reader.push('\n', output));
  assert(output.tile.state == TileState::Empty);
}

static void testResetAndExpiry() {
  TilePresence presence;
  assert(presence.report.state == TileState::Unavailable);
  assert(presence.update({{TileState::Blue, 1, "PT-UNK", 500}, -72}, 0xFFFFFF00));
  assert(!presence.update({{TileState::Blue, 1, "PT-UNK", 550}, -64}, 0xFFFFFF10));
  assert(presence.report.strength == 550 && presence.rssi == -64);
  assert(!presence.expire(0x00000100, 600));
  assert(presence.expire(0x00000200, 600));
  assert(presence.report.tile == 1 && presence.report.state == TileState::Unavailable);
  assert(presence.report.strength == 0 && presence.rssi == 0);
  assert(!presence.expire(0x00000300, 600));
  assert(presence.update({{TileState::Empty, 1, "PT-UNK", 0}, -70}, 0x00000400));
}

int main() {
  testRadioWireFormat();
  testSerialWireFormat();
  testBufferedResynchronization();
  testResetAndExpiry();
  puts("4 Ballpoint protocol tests passed");
}
