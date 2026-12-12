#include <Arduino.h>
#include <EEPROM.h>
#include <Wire.h>
#include <util/atomic.h>

#include "panel_profile.h"

namespace {

using namespace ballpoint::panel;

static_assert(kReportSize <= TWI_BUFFER_LENGTH, "Panel reports must fit a Wire transaction");
constexpr uint8_t kModePin = PIN_PA3;
constexpr uint8_t kArduinoPins[] = {PIN_PA4, PIN_PA5, PIN_PA6, PIN_PA7, PIN_PB0, PIN_PB1, PIN_PB2, PIN_PB3};
constexpr uint32_t kSampleMs = 5;
constexpr uint32_t kDiagnosticMs = 250;

Profile profile{};
Report report{};
StableInput filters[kMaxControls];
uint8_t frames[2][kReportSize];
volatile uint8_t activeFrame = 0;
bool diagnostics = false;
bool ready = false;

bool loadProfile() {
  uint8_t image[kProfileSize];
  EEPROM.get(0, image);
  return decodeProfile(image, profile);
}

uint8_t arduinoPin(uint8_t code) { return kArduinoPins[code - 4]; }

bool activeLow(uint8_t code) { return digitalRead(arduinoPin(code)) == LOW; }

uint8_t readDigit(const uint8_t* bitPins) {
  uint8_t digit = 0;
  for (uint8_t bit = 0; bit < 4; ++bit) {
    if (activeLow(bitPins[bit])) digit |= uint8_t(1u << bit);
  }
  return digit;
}

int16_t sample(const Input& input) {
  switch (input.type) {
    case InputType::Pot: {
      uint16_t sum = 0;
      for (uint8_t n = 0; n < 4; ++n) sum += analogRead(arduinoPin(input.pins[0]));
      return scalePot((sum + 2) / 4);
    }
    case InputType::TeamSwitch:
      return teamValue(activeLow(input.pins[0]), activeLow(input.pins[1]));
    case InputType::BcdPair:
      return bcdValue(readDigit(input.pins), readDigit(input.pins + 4));
    case InputType::Button:
      return activeLow(input.pins[0]) ? 1 : 0;
  }
  return kUnavailable;
}

void publishReport() {
  const uint8_t next = activeFrame ^ 1;
  encodeReport(report, frames[next]);
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { activeFrame = next; }
}

void sendReport() { Wire.write(frames[activeFrame], kReportSize); }

void printValues() {
  for (uint8_t i = 0; i < report.count; ++i) {
    if (i) Serial.print(' ');
    Serial.print(report.values[i].id);
    Serial.print('=');
    if (report.values[i].value == kUnavailable) Serial.print(F("unavailable"));
    else Serial.print(report.values[i].value);
  }
  Serial.println();
}

}  // namespace

void setup() {
  pinMode(kModePin, INPUT_PULLUP);
  delay(2);
  diagnostics = digitalRead(kModePin) == LOW;
  if (diagnostics) {
    if (!Serial.swap(1)) return;
    Serial.begin(115200);
  }
  if (!loadProfile()) {
    if (diagnostics) Serial.println(F("Ballpoint panel | invalid or missing EEPROM profile"));
    return;
  }

  report.moduleId = profile.moduleId;
  report.count = profile.count;
  for (uint8_t i = 0; i < profile.count; ++i) {
    const auto& input = profile.inputs[i];
    for (uint8_t j = 0; j < pinCount(input.type); ++j) {
      pinMode(arduinoPin(input.pins[j]), input.type == InputType::Pot ? INPUT : INPUT_PULLUP);
    }
    report.values[i] = {input.id, kUnavailable};
  }
  publishReport();

  if (diagnostics) {
    Serial.print(F("Ballpoint panel ID "));
    Serial.print(profile.moduleId);
    Serial.print(F(" I2C 0x"));
    Serial.println(profile.address, HEX);
  } else {
    if (!Wire.swap(1)) return;
    Wire.onRequest(sendReport);
    Wire.begin(profile.address);
  }
  ready = true;
}

void loop() {
  if (!ready) return;
  static uint32_t lastSample = 0;
  static uint32_t lastPrint = 0;
  const uint32_t now = millis();
  if (now - lastSample < kSampleMs) return;
  lastSample = now;

  bool changed = false;
  for (uint8_t i = 0; i < profile.count; ++i) {
    const auto& input = profile.inputs[i];
    const int16_t raw = sample(input);
    const int16_t value = input.type == InputType::Pot ? raw : filters[i].update(raw, now);
    changed |= report.values[i].value != value;
    report.values[i].value = value;
  }
  if (changed && !diagnostics) publishReport();
  if (diagnostics && now - lastPrint >= kDiagnosticMs) {
    lastPrint = now;
    printValues();
  }
}
