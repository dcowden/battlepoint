#pragma once

#include "tile_protocol.h"

#ifndef BALLPOINT_ESPNOW_CHANNEL
#define BALLPOINT_ESPNOW_CHANNEL 1
#endif

namespace ballpoint {

constexpr uint8_t kEspNowTileChannel = BALLPOINT_ESPNOW_CHANNEL;
static_assert(BALLPOINT_ESPNOW_CHANNEL >= 1 && BALLPOINT_ESPNOW_CHANNEL <= 11,
              "ESP-NOW tile channel must be 1 through 11");
constexpr TileState kMagnetOnly = static_cast<TileState>('M');
constexpr size_t kEspNowTileBufferSize = sizeof("CS-99,T,PT-12345,9999");

inline uint16_t espNowTileStrength(float strength) {
  if (!(strength > 0.0f)) return 0;
  if (strength >= kMaxStrength) return kMaxStrength;
  return static_cast<uint16_t>(strength + 0.5f);
}

inline bool validEspNowTile(const TileReport& report) {
  TileReport validated = report;
  // M is a legacy Control Squares state specific to this transport.
  if (validated.state == kMagnetOnly) validated.state = TileState::Empty;
  return validated.state != TileState::Unavailable && validTileReport(validated);
}

// The original BLE application payload, without the BLE manufacturer ID.
inline size_t encodeEspNowTile(const TileReport& report, char (&payload)[kEspNowTileBufferSize]) {
  if (!validEspNowTile(report)) return 0;
  const int size = snprintf(payload, sizeof(payload), "CS-%02u,%c,%s,%u", unsigned(report.tile),
                            static_cast<char>(report.state), report.player, unsigned(report.strength));
  return size > 0 && size_t(size) < sizeof(payload) ? size_t(size) : 0;
}

inline bool decodeEspNowTile(const char* data, size_t length, TileReport& report) {
  if (data == nullptr || length < sizeof("CS-01,R,A,0") - 1 || length >= kEspNowTileBufferSize ||
      memchr(data, '\0', length) != nullptr) return false;
  char payload[kEspNowTileBufferSize];
  memcpy(payload, data, length);
  payload[length] = '\0';
  if (memcmp(payload, "CS-", 3) != 0 || !detail::digit(payload[3]) || !detail::digit(payload[4]) ||
      payload[5] != ',' || payload[7] != ',') return false;

  TileReport decoded{};
  decoded.tile = uint8_t((payload[3] - '0') * 10 + payload[4] - '0');
  decoded.state = static_cast<TileState>(payload[6]);
  const char* const player = payload + 8;
  const char* const end = strchr(player, ',');
  if (end == nullptr || size_t(end - player) >= sizeof(decoded.player)) return false;
  memcpy(decoded.player, player, size_t(end - player));
  const char* strength = end + 1;
  unsigned value;
  if (!detail::parseNumber(strength, kMaxStrength, '\0', value)) return false;
  decoded.strength = uint16_t(value);
  if (!validEspNowTile(decoded)) return false;
  report = decoded;
  return true;
}

}  // namespace ballpoint
