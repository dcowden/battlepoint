#pragma once

#include "tile_protocol.h"

namespace ballpoint {

class TileInputs {
 public:
  using Records = TilePresence[kMaxTileNumber + 1];

  bool begin(bool enableUart);
  void poll(uint32_t now);
  const Records& records() const { return tiles_; }
  void setEspNowTrace(bool enabled) { traceEspNow_ = enabled; }

 private:
  void update(const UartReport& report, uint32_t now, bool viaEspNow);
  void log(uint8_t id) const;

  Records tiles_{};
  bool espNowSource_[kMaxTileNumber + 1]{};
  bool uartEnabled_ = false;
  bool traceEspNow_ = false;
  UartLineReader readerInput_;
};

}  // namespace ballpoint
