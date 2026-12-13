#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace ballpoint {

constexpr size_t kRadioPayloadSize = 32;
constexpr size_t kUartBufferSize = 40;
constexpr uint32_t kUartBaud = 115200;
constexpr uint32_t kRadioExpiryMs = 7500;
constexpr uint32_t kUartRefreshMs = 5000;
constexpr uint32_t kUartExpiryMs = 12000;
constexpr uint8_t kMaxTileNumber = 99;
constexpr uint16_t kMaxStrength = 9999;
constexpr char kUnknownPlayer[] = "PT-UNK";

enum class TileState : char { Unavailable = 'U', Empty = 'N', Red = 'R', Blue = 'B', Both = 'T' };

struct TileReport {
  TileState state;
  uint8_t tile;
  char player[9];
  uint16_t strength;
};

struct RadioPayload {
  uint8_t bytes[kRadioPayloadSize];
};

struct UartReport {
  TileReport tile;
  int8_t rssi;
};

inline bool validTileReport(const TileReport& report) {
  switch (report.state) {
    case TileState::Unavailable:
    case TileState::Empty:
    case TileState::Red:
    case TileState::Blue:
    case TileState::Both:
      break;
    default:
      return false;
  }
  if (report.tile == 0 || report.tile > kMaxTileNumber || report.strength > kMaxStrength) return false;

  size_t length = 0;
  while (length < sizeof(report.player) && report.player[length] != '\0') {
    const char c = report.player[length++];
    if (!(c >= 'A' && c <= 'Z') && !(c >= '0' && c <= '9') && c != '-') return false;
  }
  return length != 0 && length < sizeof(report.player);
}

inline bool encodeRadio(const TileReport& report, RadioPayload& payload) {
  if (!validTileReport(report)) return false;
  payload = {};
  const int length = snprintf(reinterpret_cast<char*>(payload.bytes), sizeof(payload.bytes),
                              "BP1,%c,CS-%02u,%s,%u", static_cast<char>(report.state),
                              unsigned(report.tile), report.player, unsigned(report.strength));
  return length > 0 && size_t(length) < sizeof(payload.bytes);
}

inline size_t encodeUart(const TileReport& report, int8_t rssi, char (&line)[kUartBufferSize]) {
  if (!validTileReport(report) || rssi > 0 || rssi < -127) return 0;
  const int length = snprintf(line, sizeof(line), "BP1,%c,CS-%02u,%s,%u,%d\n",
                              static_cast<char>(report.state), unsigned(report.tile),
                              report.player, unsigned(report.strength), int(rssi));
  return length > 0 && size_t(length) < sizeof(line) ? size_t(length) : 0;
}

namespace detail {

inline bool digit(char c) { return c >= '0' && c <= '9'; }

inline bool parseNumber(const char*& cursor, unsigned max, char delimiter, unsigned& number) {
  if (!digit(*cursor)) return false;
  number = 0;
  do {
    number = number * 10 + unsigned(*cursor++ - '0');
    if (number > max) return false;
  } while (digit(*cursor));
  if (*cursor != delimiter) return false;
  if (delimiter != '\0') ++cursor;
  return true;
}

inline bool parseTile(const char*& cursor, char endOfStrength, TileReport& report) {
  if (strncmp(cursor, "BP1,", 4) != 0 || strlen(cursor) < 15) return false;
  cursor += 4;
  report.state = static_cast<TileState>(*cursor++);
  if (strncmp(cursor, ",CS-", 4) != 0) return false;
  cursor += 4;
  if (!digit(cursor[0]) || !digit(cursor[1]) || cursor[2] != ',') return false;
  report.tile = uint8_t((cursor[0] - '0') * 10 + (cursor[1] - '0'));
  cursor += 3;

  const char* playerEnd = strchr(cursor, ',');
  if (playerEnd == nullptr || size_t(playerEnd - cursor) >= sizeof(report.player)) return false;
  const size_t playerLength = size_t(playerEnd - cursor);
  memcpy(report.player, cursor, playerLength);
  report.player[playerLength] = '\0';
  cursor = playerEnd + 1;

  unsigned strength;
  if (!parseNumber(cursor, kMaxStrength, endOfStrength, strength)) return false;
  report.strength = uint16_t(strength);
  return validTileReport(report);
}

}  // namespace detail

inline bool decodeRadio(const RadioPayload& payload, TileReport& report) {
  const char* const text = reinterpret_cast<const char*>(payload.bytes);
  const auto* end = static_cast<const char*>(memchr(text, '\0', sizeof(payload.bytes)));
  if (end == nullptr) return false;
  for (const char* p = end + 1; p < text + sizeof(payload.bytes); ++p) {
    if (*p != '\0') return false;
  }
  const char* cursor = text;
  TileReport decoded{};
  if (!detail::parseTile(cursor, '\0', decoded)) return false;
  report = decoded;
  return true;
}

inline bool decodeUart(const char* line, UartReport& report) {
  UartReport decoded{};
  if (!detail::parseTile(line, ',', decoded.tile)) return false;
  const bool negative = *line == '-';
  if (negative) ++line;
  unsigned rssi;
  if (!detail::parseNumber(line, negative ? 127 : 0, '\0', rssi)) return false;
  decoded.rssi = static_cast<int8_t>(negative ? -int(rssi) : int(rssi));
  report = decoded;
  return true;
}

class UartLineReader {
public:
  bool push(char byte, UartReport& report) {
    if (byte == '\n') {
      if (size_ && line_[size_ - 1] == '\r') --size_;
      line_[size_] = '\0';
      const bool valid = !discard_ && decodeUart(line_, report);
      size_ = 0;
      discard_ = false;
      return valid;
    }
    if (byte == '\0' || size_ == sizeof(line_) - 1) discard_ = true;
    if (!discard_) line_[size_++] = byte;
    return false;
  }

private:
  char line_[kUartBufferSize]{};
  size_t size_ = 0;
  bool discard_ = false;
};

struct TilePresence {
  TileReport report{TileState::Unavailable, 0, "PT-UNK", 0};
  uint32_t lastSeen = 0;
  int8_t rssi = 0;

  bool update(const UartReport& incoming, uint32_t now) {
    const bool changed = report.tile != incoming.tile.tile || report.state != incoming.tile.state ||
                         strcmp(report.player, incoming.tile.player) != 0;
    report = incoming.tile;
    rssi = incoming.rssi;
    lastSeen = now;
    return changed;
  }

  bool expire(uint32_t now, uint32_t timeout) {
    if ((report.state == TileState::Unavailable && rssi == 0) || now - lastSeen < timeout) return false;
    report.state = TileState::Unavailable;
    memcpy(report.player, kUnknownPlayer, sizeof(kUnknownPlayer));
    report.strength = 0;
    rssi = 0;
    return true;
  }
};

}  // namespace ballpoint
