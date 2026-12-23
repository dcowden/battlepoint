#include <Arduino.h>
#include <Wire.h>

#include "../../common/panel_protocol.h"
#include "panel_monitor.h"

namespace panel_monitor {
namespace {

namespace panel = ballpoint::panel;
static_assert(panel::kReportSize <= BUFFER_LENGTH, "Panel report must fit in one Wire read");

constexpr uint32_t kPollMs = 100;
enum class Status { Idle, Online, NoReply, Partial, Timeout, Invalid };
Status lastStatus = Status::Idle;
panel::ModuleState module;
uint8_t testAddress = 0;
uint32_t lastPoll = 0;

Status readReport(panel::Report& report) {
  uint8_t data[panel::kReportSize];
  Wire.clearWireTimeoutFlag();
  const uint8_t count = Wire.requestFrom(testAddress, uint8_t(sizeof(data)));
  for (uint8_t i = 0; i < count; ++i) {
    const int value = Wire.read();
    if (value < 0) return Status::Partial;
    data[i] = uint8_t(value);
  }
  if (Wire.getWireTimeoutFlag()) return Status::Timeout;
  if (count == 0) return Status::NoReply;
  if (count != sizeof(data)) return Status::Partial;
  return panel::decodeReport(data, sizeof(data), report) ? Status::Online : Status::Invalid;
}

void printReport(const panel::Report& report) {
  Serial.print(F("ID "));
  Serial.print(report.moduleId);
  for (uint8_t i = 0; i < report.count; ++i) {
    Serial.print(F(" c"));
    Serial.print(report.values[i].id);
    Serial.print(F("="));
    if (report.values[i].value == panel::kUnavailable) Serial.print(F("unavailable"));
    else Serial.print(report.values[i].value);
  }
  Serial.println();
}

void printError(Status status) {
  switch (status) {
    case Status::NoReply: Serial.println(F("No I2C reply")); break;
    case Status::Partial: Serial.println(F("Incomplete I2C report")); break;
    case Status::Timeout: Serial.println(F("I2C timeout")); break;
    case Status::Invalid: Serial.println(F("Invalid panel report")); break;
    default: break;
  }
}

}  // namespace

void start(uint8_t address) {
  if (!testAddress) {
    Wire.begin();
    Wire.setClock(100000);
    Wire.setWireTimeout(5000, true);
  }
  testAddress = address;
  lastStatus = Status::Idle;
  lastPoll = millis() - kPollMs;
  Serial.print(F("Testing I2C 0x"));
  Serial.print(testAddress, HEX);
  Serial.println(F(" | type stop to exit"));
}

bool stop() {
  if (!testAddress) return false;
  testAddress = 0;
  Wire.end();
  return true;
}

void poll(uint32_t now) {
  if (!testAddress || now - lastPoll < kPollMs) return;
  lastPoll = now;
  panel::Report report{};
  const Status status = readReport(report);
  if (status == Status::Online) {
    const bool changed = module.accept(report, now);
    if (lastStatus != status || changed) printReport(report);
  } else if (lastStatus != status) {
    printError(status);
  }
  lastStatus = status;
}

}  // namespace panel_monitor
