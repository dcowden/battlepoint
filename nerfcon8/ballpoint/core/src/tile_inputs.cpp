#include "tile_inputs.h"

#include <Arduino.h>

#include "espnow_tile_receiver.h"

namespace ballpoint {

bool TileInputs::begin(bool enableUart) {
  uartEnabled_ = enableUart;
  if (uartEnabled_) {
    Serial2.setRxBufferSize(1024);
    Serial2.begin(kUartBaud, SERIAL_8N1, 16, -1);
    Serial.println("Ballpoint | listening for tile reader on UART2 RX GPIO16");
  }
  return beginEspNowTileReceiver();
}

void TileInputs::poll(uint32_t now) {
  if (uartEnabled_) {
    UartReport incoming{};
    for (unsigned i = 0; i < 128; ++i) {
      const int next = Serial2.read();
      if (next < 0) break;
      if (readerInput_.push(char(next), incoming)) update(incoming, now, false);
    }
  }

  TileReport radioReport{};
  for (unsigned i = 0; i < 32 && readEspNowTile(radioReport); ++i) {
    update({radioReport, 0}, now, true);
  }

  for (uint8_t id = 1; id <= kMaxTileNumber; ++id) {
    const uint32_t expiry = espNowSource_[id] ? kRadioExpiryMs : kUartExpiryMs;
    if (tiles_[id].expire(now, expiry)) log(id);
  }
}

void TileInputs::update(const UartReport& report, uint32_t now, bool viaEspNow) {
  const uint8_t id = report.tile.tile;
  const bool sourceChanged = espNowSource_[id] != viaEspNow;
  espNowSource_[id] = viaEspNow;
  const bool changed = tiles_[id].update(report, now);
  if (viaEspNow && traceEspNow_) {
    Serial.print("RX ");
    logEspNowTile(report.tile);
  } else if (changed || sourceChanged) {
    log(id);
  }
}

void TileInputs::log(uint8_t id) const {
  const TilePresence& tile = tiles_[id];
  if (espNowSource_[id]) {
    logEspNowTile(tile.report);
  } else {
    char line[kUartBufferSize];
    if (encodeUart(tile.report, tile.rssi, line)) Serial.print(line);
  }
}

}  // namespace ballpoint
