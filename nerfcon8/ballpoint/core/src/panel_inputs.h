#pragma once

#include <Wire.h>

#include "panel_protocol.h"

namespace ballpoint {

class PanelInputs {
  static constexpr uint8_t kModuleCount = 8;

public:
  explicit PanelInputs(uint8_t slots = kModuleCount, bool trace = true)
      : slots_(slots <= kModuleCount ? slots : kModuleCount), trace_(trace) {}

  bool begin(uint8_t sda = 21, uint8_t scl = 22);
  void poll(uint32_t now);
  bool read(uint8_t moduleId, uint8_t controlId, uint32_t now, int16_t& value) const;
  bool online(uint8_t moduleId, uint32_t now) const;

private:
  struct Module {
    uint8_t address;
    uint8_t id;
    panel::ModuleState state;
  };

  Module modules_[kModuleCount] = {
      {0x30, 1, {}}, {0x31, 2, {}}, {0x32, 3, {}}, {0x33, 4, {}},
      {0x34, 5, {}}, {0x35, 6, {}}, {0x36, 7, {}}, {0x37, 8, {}},
  };
  const uint8_t slots_;
  const bool trace_;
  uint8_t nextModule_ = 0;
  uint32_t lastPoll_ = 0;
  bool started_ = false;
};

}  // namespace ballpoint
