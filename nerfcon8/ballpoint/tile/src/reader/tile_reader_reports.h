#pragma once

#include "tile_protocol.h"

namespace ballpoint {

class TileReaderReports {
 public:
  void receive(const RadioPayload& payload, int8_t rssi, uint32_t receivedAt) {
    TileReport report{};
    if (!decodeRadio(payload, report)) return;
    auto& entry = entries_[report.tile - 1];  // The decoder validates IDs 1 through 99.
    if (entry.presence.update({report, rssi}, receivedAt)) entry.pending = true;
  }

  void update(uint32_t now) {
    const bool refresh = now - lastRefresh_ >= kUartRefreshMs;
    if (refresh) lastRefresh_ = now;
    for (auto& entry : entries_) {
      if (entry.presence.report.tile == 0) continue;
      const bool expired = entry.presence.expire(now, kRadioExpiryMs);
      if (expired || refresh) entry.pending = true;
    }
  }

  size_t takePending(char (&line)[kUartBufferSize]) {
    for (size_t offset = 0; offset < kMaxTileNumber; ++offset) {
      const size_t index = (nextTile_ + offset) % kMaxTileNumber;
      auto& entry = entries_[index];
      if (!entry.pending) continue;
      entry.pending = false;
      nextTile_ = (index + 1) % kMaxTileNumber;
      return encodeUart(entry.presence.report, entry.presence.rssi, line);
    }
    return 0;
  }

 private:
  struct Entry {
    TilePresence presence;
    bool pending = false;
  };

  Entry entries_[kMaxTileNumber];
  uint32_t lastRefresh_ = 0;
  size_t nextTile_ = 0;
};

}  // namespace ballpoint
