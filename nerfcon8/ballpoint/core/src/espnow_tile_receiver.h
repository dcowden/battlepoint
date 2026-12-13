#pragma once

#include "tile_protocol.h"

namespace ballpoint {

bool beginEspNowTileReceiver();
bool readEspNowTile(TileReport& report);
void logEspNowTile(const TileReport& report);

}  // namespace ballpoint
