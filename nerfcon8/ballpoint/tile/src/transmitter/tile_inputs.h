#pragma once

#include "tile_protocol.h"

namespace ballpoint {

struct TileReading {
  TileState state;
  uint16_t strength;
};

inline TileReading resolveTileReading(bool redPressed, bool bluePressed, TileReading magnet) {
  if (redPressed && bluePressed) return {TileState::Both, 0};
  if (redPressed) return {TileState::Red, 0};
  if (bluePressed) return {TileState::Blue, 0};
  return magnet;
}

}  // namespace ballpoint
