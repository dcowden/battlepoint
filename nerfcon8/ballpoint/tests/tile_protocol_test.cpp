#include "tile_protocol.h"
#include "../tile/src/reader/tile_reader_reports.h"
#include "../tile/src/transmitter/tile_inputs.h"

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

static void testBothTeamsReachTheEsp32() {
  const TileReading reading = resolveTileReading(true, true, {TileState::Empty, 0});
  const TileReport input{reading.state, 4, "PT-UNK", reading.strength};
  RadioPayload payload{};
  assert(encodeRadio(input, payload));
  TileReport received{};
  assert(decodeRadio(payload, received));
  char line[kUartBufferSize];
  assert(encodeUart(received, -72, line) != 0);
  assert(strcmp(line, "BP1,T,CS-04,PT-UNK,0,-72\n") == 0);

  UartLineReader reader;
  UartReport output{};
  for (const char* byte = line; *byte != '\0'; ++byte) {
    assert(reader.push(*byte, output) == (*byte == '\n'));
  }
  TilePresence presence;
  assert(presence.update(output, 100));
  assert(static_cast<char>(presence.report.state) == 'T');
  assert(presence.report.tile == 4 && presence.report.strength == 0 && presence.rssi == -72);
  assert(presence.expire(8000, kRadioExpiryMs));
  assert(presence.report.state == TileState::Unavailable);
}

static void testSwitchesAndMagnetResolveToOneReport() {
  const TileReading empty{TileState::Empty, 0};
  const TileReading magnet{TileState::Blue, 1250};
  assert(resolveTileReading(false, false, empty).state == TileState::Empty);
  assert(resolveTileReading(true, false, empty).state == TileState::Red);
  assert(resolveTileReading(false, true, empty).state == TileState::Blue);
  const TileReading overridden = resolveTileReading(true, false, magnet);
  assert(overridden.state == TileState::Red && overridden.strength == 0);
  const TileReading magnetic = resolveTileReading(false, false, magnet);
  assert(magnetic.state == TileState::Blue && magnetic.strength == 1250);
  const TileReading unavailable{TileState::Unavailable, 0};
  assert(resolveTileReading(false, false, unavailable).state == TileState::Unavailable);
  assert(resolveTileReading(false, true, unavailable).state == TileState::Blue);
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

static void testReaderDiscoversAnyValidTileId() {
  TileReaderReports reader;
  char line[kUartBufferSize];
  reader.update(5000);
  assert(reader.takePending(line) == 0);

  RadioPayload invalid{};
  memcpy(invalid.bytes, "BP1,R,CS-00,PT-UNK,0", sizeof("BP1,R,CS-00,PT-UNK,0"));
  reader.receive(invalid, -68, 5010);
  assert(reader.takePending(line) == 0);

  RadioPayload payload{};
  assert(encodeRadio({TileState::Red, 1, "PT-UNK", 0}, payload));
  reader.receive(payload, -68, 5020);
  assert(encodeRadio({TileState::Both, 99, "PT-UNK", 0}, payload));
  reader.receive(payload, -73, 5030);
  assert(reader.takePending(line) != 0 && strcmp(line, "BP1,R,CS-01,PT-UNK,0,-68\n") == 0);
  assert(reader.takePending(line) != 0 && strcmp(line, "BP1,T,CS-99,PT-UNK,0,-73\n") == 0);
  assert(reader.takePending(line) == 0);
}

static void testDiscoveredTileRefreshesExpiresAndRecovers() {
  TileReaderReports reader;
  char line[kUartBufferSize];
  RadioPayload payload{};
  assert(encodeRadio({TileState::Blue, 42, "PT-UNK", 0}, payload));
  reader.receive(payload, -72, 100);
  assert(reader.takePending(line) != 0 && strcmp(line, "BP1,B,CS-42,PT-UNK,0,-72\n") == 0);
  reader.receive(payload, -70, 1000);
  assert(reader.takePending(line) == 0);
  reader.update(5000);
  assert(reader.takePending(line) != 0 && strcmp(line, "BP1,B,CS-42,PT-UNK,0,-70\n") == 0);
  assert(reader.takePending(line) == 0);
  reader.update(8499);
  assert(reader.takePending(line) == 0);
  reader.update(8500);
  assert(reader.takePending(line) != 0 && strcmp(line, "BP1,U,CS-42,PT-UNK,0,0\n") == 0);
  assert(reader.takePending(line) == 0);
  reader.receive(payload, -69, 9000);
  assert(reader.takePending(line) != 0 && strcmp(line, "BP1,B,CS-42,PT-UNK,0,-69\n") == 0);
}

int main() {
  testRadioWireFormat();
  testSerialWireFormat();
  testBothTeamsReachTheEsp32();
  testSwitchesAndMagnetResolveToOneReport();
  testBufferedResynchronization();
  testResetAndExpiry();
  testReaderDiscoversAnyValidTileId();
  testDiscoveredTileRefreshesExpiresAndRecovers();
  puts("8 Ballpoint tile and protocol tests passed");
}
