#include <Arduino.h>

#include "panel_inputs.h"

namespace ballpoint {

namespace {

constexpr uint8_t kSdaPin = 21;
constexpr uint8_t kSclPin = 22;
constexpr uint32_t kBusClock = 100000;
constexpr uint32_t kPollMs = 8;

void printReport(const panel::Report& report) {
  Serial.printf("Panel %u", unsigned(report.moduleId));
  for (uint8_t i = 0; i < report.count; ++i) {
    const auto& value = report.values[i];
    if (value.value == panel::kUnavailable) Serial.printf(" %u=unavailable", unsigned(value.id));
    else Serial.printf(" %u=%d", unsigned(value.id), int(value.value));
  }
  Serial.println();
}

}  // namespace

bool PanelInputs::begin() {
  started_ = Wire.begin(kSdaPin, kSclPin, kBusClock);
  if (started_) Wire.setTimeOut(5);
  return started_;
}

void PanelInputs::poll(uint32_t now) {
  if (!started_ || now - lastPoll_ < kPollMs) return;
  lastPoll_ = now;
  for (auto& module : modules_) {
    if (module.state.expire(now)) Serial.printf("Panel %u unavailable\n", unsigned(module.id));
  }

  auto& module = modules_[nextModule_];
  nextModule_ = (nextModule_ + 1) % kModuleCount;
  const size_t count = Wire.requestFrom(module.address, panel::kReportSize, true);
  if (count != panel::kReportSize) {
    while (Wire.read() >= 0) {}  // Discard any partial reply before the next poll.
    return;
  }
  uint8_t bytes[panel::kReportSize];
  for (auto& byte : bytes) {
    int raw = Wire.read();
    if (raw < 0) return;
    byte = uint8_t(raw);
  }
  panel::Report report{};
  if (panel::decodeReport(bytes, sizeof(bytes), report) && report.moduleId == module.id &&
      module.state.accept(report, now)) printReport(report);
}

bool PanelInputs::read(uint8_t moduleId, uint8_t controlId, uint32_t now, int16_t& value) const {
  for (const auto& module : modules_) {
    if (module.id == moduleId) return module.state.read(controlId, now, value);
  }
  return false;
}

}  // namespace ballpoint
