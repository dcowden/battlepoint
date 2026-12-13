#include "espnow_tile_protocol.h"

#include <assert.h>
#include <string.h>

using namespace ballpoint;

int main() {
  char payload[kEspNowTileBufferSize];
  const TileReport original{TileState::Red, 4, "PT-UNK", 123};
  const size_t length = encodeEspNowTile(original, payload);
  assert(length == 18 && strcmp(payload, "CS-04,R,PT-UNK,123") == 0);

  TileReport decoded{};
  assert(decodeEspNowTile(payload, length, decoded));
  assert(decoded.state == TileState::Red && decoded.tile == 4 && decoded.strength == 123);
  assert(strcmp(decoded.player, "PT-UNK") == 0);

  const char states[] = {'B', 'T', 'M', 'N'};
  for (const char state : states) {
    TileReport report{static_cast<TileState>(state), 99, "PT-12345", 9999};
    const size_t size = encodeEspNowTile(report, payload);
    assert(size == sizeof(payload) - 1);
    assert(decodeEspNowTile(payload, size, decoded));
    assert(decoded.tile == 99 && decoded.state == report.state && decoded.strength == 9999);
    assert(strcmp(decoded.player, report.player) == 0);
  }

  const char* invalid[] = {
      "CS-00,R,PT-UNK,123", "CS-100,R,PT-UNK,123", "CS-04,?,PT-UNK,123", "CS-04,U,PT-UNK,0",
      "CS-04,R,,123", "CS-04,R,pt-unk,123", "CS-04,R,PT-UNK,-1", "CS-04,R,PT-UNK,10000",
      "CS-04,R,PT-UNK,123,0", "CS-04,R,PT-UNK,123\n", "BP1,R,CS-04,PT-UNK,123",
  };
  for (const char* packet : invalid) assert(!decodeEspNowTile(packet, strlen(packet), decoded));
  assert(!decodeEspNowTile(payload, sizeof(payload), decoded));
  assert(!decodeEspNowTile(nullptr, 0, decoded));
  const char hidden[] = "CS-04,R,PT-UNK,1\0X";
  assert(!decodeEspNowTile(hidden, sizeof(hidden) - 1, decoded));

  assert(espNowTileStrength(-2.0f) == 0);
  assert(espNowTileStrength(123.5f) == 124);
  assert(espNowTileStrength(10000.0f) == 9999);
}
