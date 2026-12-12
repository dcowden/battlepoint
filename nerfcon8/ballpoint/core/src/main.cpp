#include <Arduino.h>

#include "panel_inputs.h"
#include "sound.h"
#include "tile_protocol.h"

namespace {

using namespace ballpoint;

constexpr int kReaderRxPin = 16;
constexpr size_t kReaderRxBufferSize = 1024;
constexpr int kDfPlayerRxPin = 33;
constexpr int kDfPlayerTxPin = 32;
UartLineReader readerInput;
TilePresence tiles[kMaxTileNumber + 1];
PanelInputs panelInputs;

void logTile(const TilePresence& tile) {
  char line[kUartBufferSize];
  if (encodeUart(tile.report, tile.rssi, line)) Serial.print(line);
}

}  // namespace

void setup() {
  Serial.begin(115200);
  sound_init(kDfPlayerRxPin, kDfPlayerTxPin);
  play_random_startup();
  Serial2.setRxBufferSize(kReaderRxBufferSize);
  Serial2.begin(kUartBaud, SERIAL_8N1, kReaderRxPin, -1);
  if (!panelInputs.begin()) Serial.println("Ballpoint core | panel I2C failed to start");
  Serial.println("Ballpoint core | listening for tile reader on UART2 RX GPIO16");
}

void loop() {
  const uint32_t now = millis();
  UartReport incoming{};
  for (unsigned i = 0; i < 128; ++i) {
    const int next = Serial2.read();
    if (next < 0) break;
    if (readerInput.push(char(next), incoming)) {
      auto& tile = tiles[incoming.tile.tile];
      if (tile.update(incoming, now)) logTile(tile);
    }
  }
  for (auto& tile : tiles) {
    if (tile.expire(now, kUartExpiryMs)) logTile(tile);
  }
  panelInputs.poll(now);
  delay(1);
}
