#pragma once

#include <stddef.h>

#include "../conveyor_speed.h"
#include "color_autotune.h"
#include "stack_light.h"

namespace ballpoint {

struct ReceiverSettings {
  ColorCalibration calibration{};
  float kp = 0.0015f;
  float ki = 0.0f;
  float kd = 0.0f;
  float fallbackMinRpm = kGameSpeedFloorLowRpm;
  int8_t fallbackTeam = 0;
  uint8_t fallbackWin = 10;
  uint8_t localSwitch = 1;
  uint8_t stackBrightness = kStackLightBrightness;
  uint8_t lampOn = 1;
  uint8_t sensorHighGain = 0;  // Uses a formerly zero reserved byte so older records select 4x.
  // A zero offset preserves the original tuning in existing EEPROM records.
  uint8_t startupDutyOffset = 0;
  uint8_t hold20DutyOffset = 0;

  uint16_t startupPermille() const {
    return startupDutyOffset ? 749u + startupDutyOffset : kConveyorDefaultStartupPermille;
  }

  uint16_t hold20Permille() const {
    return hold20DutyOffset ? 599u + hold20DutyOffset : kConveyorDefaultHold20Permille;
  }

  bool setConveyorDrive(int startup, int hold20) {
    if (startup < 750 || startup > 1000 || hold20 < 600 || hold20 > 850) return false;
    startupDutyOffset = uint8_t(startup - 749);
    hold20DutyOffset = uint8_t(hold20 - 599);
    return true;
  }

  bool valid() const {
    const auto& colors = calibration.colors;
    const bool defaultColors = colors.radii[0] == 0 && colors.radii[1] == 0 && colors.radii[2] == 0;
    return calibration.exit < calibration.enter && calibration.enter < BallSensor::kSaturationCount &&
           (defaultColors || colors.valid()) &&
           kp >= 0.0f && kp <= 10.0f && ki >= 0.0f && ki <= 10.0f && kd >= 0.0f && kd <= 10.0f &&
           fallbackMinRpm >= kGameSpeedFloorLowRpm && fallbackMinRpm <= kGameSpeedFloorHighRpm &&
           fallbackTeam >= -1 && fallbackTeam <= 1 && fallbackWin >= 1 && fallbackWin <= 99 &&
           localSwitch <= 1 && lampOn <= 1 && sensorHighGain <= 1 &&
           startupPermille() <= 1000 && hold20Permille() <= 850;
  }
};

struct ReceiverSettingsRecord {
  uint32_t magic;
  uint16_t version;
  uint16_t payloadSize;
  ReceiverSettings settings;
  uint32_t checksum;
};

static_assert(sizeof(ReceiverSettings) == 76 && sizeof(ReceiverSettingsRecord) == 88,
              "Update the EEPROM format version when its layout changes");

inline uint32_t settingsChecksum(const ReceiverSettingsRecord& record) {
  const auto* bytes = reinterpret_cast<const uint8_t*>(&record);
  uint32_t hash = 2166136261u;
  for (size_t i = 0; i < offsetof(ReceiverSettingsRecord, checksum); ++i) {
    hash = (hash ^ bytes[i]) * 16777619u;
  }
  return hash;
}

inline ReceiverSettingsRecord encodeSettings(const ReceiverSettings& settings) {
  ReceiverSettingsRecord record{0x42504341u, 2, sizeof(settings), settings, 0};
  record.checksum = settingsChecksum(record);
  return record;
}

inline bool decodeSettings(const ReceiverSettingsRecord& record, ReceiverSettings& settings) {
  const auto format = encodeSettings(ReceiverSettings{});
  if (record.magic != format.magic || (record.version != 1 && record.version != format.version) ||
      record.payloadSize != format.payloadSize || record.checksum != settingsChecksum(record)) return false;
  auto decoded = record.settings;
  // Version 1 stored the fallback top speed. Early version 2 records allowed a 20 RPM floor.
  const bool oldFloor = decoded.fallbackMinRpm >= 20.0f && decoded.fallbackMinRpm < kGameSpeedFloorLowRpm;
  if (record.version == 1 || oldFloor) decoded.fallbackMinRpm = kGameSpeedFloorLowRpm;
  if (!decoded.valid()) return false;
  settings = decoded;
  return true;
}

}  // namespace ballpoint
