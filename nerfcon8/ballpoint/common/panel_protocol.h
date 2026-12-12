#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace ballpoint {
namespace panel {

constexpr uint8_t kMaxControls = 8;
constexpr uint8_t kVersion = 1;
constexpr uint8_t kReportMagic = 0xBC;
constexpr size_t kReportSize = 4 + kMaxControls * 3 + 1;
constexpr int16_t kUnavailable = INT16_MIN;
constexpr uint32_t kStaleMs = 250;

struct ControlValue {
  uint8_t id;
  int16_t value;
};

struct Report {
  uint8_t moduleId;
  uint8_t count;
  ControlValue values[kMaxControls];
};

inline uint8_t crc8(const uint8_t* bytes, size_t size) {
  uint8_t crc = 0;
  for (size_t i = 0; i < size; ++i) {
    crc ^= bytes[i];
    for (uint8_t bit = 0; bit < 8; ++bit) {
      crc = (crc & 0x80) ? uint8_t((crc << 1) ^ 0x07) : uint8_t(crc << 1);
    }
  }
  return crc;
}

inline bool validAddress(uint8_t address) { return address >= 0x08 && address <= 0x77; }

inline void encodeReport(const Report& report, uint8_t (&out)[kReportSize]) {
  memset(out, 0, sizeof(out));
  out[0] = kReportMagic;
  out[1] = kVersion;
  out[2] = report.moduleId;
  out[3] = report.count;
  for (uint8_t i = 0; i < report.count && i < kMaxControls; ++i) {
    const uint16_t value = uint16_t(report.values[i].value);
    out[4 + 3 * i] = report.values[i].id;
    out[5 + 3 * i] = uint8_t(value);
    out[6 + 3 * i] = uint8_t(value >> 8);
  }
  out[kReportSize - 1] = crc8(out, kReportSize - 1);
}

inline bool decodeReport(const uint8_t* bytes, size_t size, Report& report) {
  if (size != kReportSize || bytes[0] != kReportMagic || bytes[1] != kVersion || bytes[2] == 0 ||
      bytes[3] == 0 || bytes[3] > kMaxControls || crc8(bytes, size - 1) != bytes[size - 1]) return false;

  Report decoded{bytes[2], bytes[3], {}};
  for (uint8_t i = 0; i < decoded.count; ++i) {
    const uint8_t id = bytes[4 + 3 * i];
    if (id == 0) return false;
    for (uint8_t prior = 0; prior < i; ++prior) {
      if (decoded.values[prior].id == id) return false;
    }
    const uint16_t raw = uint16_t(bytes[5 + 3 * i]) | (uint16_t(bytes[6 + 3 * i]) << 8);
    const int16_t value = raw <= INT16_MAX ? int16_t(raw) : int16_t(int32_t(raw) - 65536L);
    if (value != kUnavailable && (value < -1024 || value > 1024)) return false;
    decoded.values[i] = {id, value};
  }
  report = decoded;
  return true;
}

class ModuleState {
public:
  bool accept(const Report& incoming, uint32_t now) {
    bool changed = !fresh(now) || report_.moduleId != incoming.moduleId || report_.count != incoming.count;
    for (uint8_t i = 0; i < incoming.count && !changed; ++i) {
      changed = report_.values[i].id != incoming.values[i].id || report_.values[i].value != incoming.values[i].value;
    }
    report_ = incoming;
    lastSeen_ = now;
    online_ = true;
    return changed;
  }

  bool expire(uint32_t now) {
    if (!online_ || fresh(now)) return false;
    online_ = false;
    return true;
  }

  bool read(uint8_t controlId, uint32_t now, int16_t& value) const {
    if (!fresh(now)) return false;
    for (uint8_t i = 0; i < report_.count; ++i) {
      if (report_.values[i].id == controlId && report_.values[i].value != kUnavailable) {
        value = report_.values[i].value;
        return true;
      }
    }
    return false;
  }

private:
  bool fresh(uint32_t now) const { return online_ && now - lastSeen_ < kStaleMs; }

  Report report_{};
  uint32_t lastSeen_ = 0;
  bool online_ = false;
};

}  // namespace panel
}  // namespace ballpoint
