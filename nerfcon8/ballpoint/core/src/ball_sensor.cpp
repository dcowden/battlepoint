#include "ball_sensor.h"

#include <Arduino.h>
#include <Wire.h>

namespace ballpoint {
namespace {

constexpr uint8_t kAddress = 0x29;
constexpr uint8_t kCommand = 0x80;
constexpr uint8_t kAutoIncrement = 0x20;
constexpr uint8_t kEnable = 0x00;
constexpr uint8_t kAtime = 0x01;
constexpr uint8_t kControl = 0x0F;
constexpr uint8_t kId = 0x12;
constexpr uint8_t kStatus = 0x13;
constexpr uint8_t kPowerOn = 0x01;
constexpr uint8_t kEnableAdc = 0x02;
constexpr uint8_t kDataValid = 0x01;

uint16_t word(const uint8_t* bytes) {
  return uint16_t(bytes[0]) | (uint16_t(bytes[1]) << 8);
}

}  // namespace

bool BallSensor::begin(Gain gain) {
  // A missing sensor is normal on the bench. Only read registers after an ACK.
  if (probeAddress() != 0) return false;
  uint8_t id = 0;
  if (!readId(id) || !supportsId(id)) return false;
  if (!writeRegister(kEnable, 0) || !writeRegister(kAtime, uint8_t(256 - kIntegrationCycles)) ||
      !writeRegister(kControl, uint8_t(gain)) || !writeRegister(kEnable, kPowerOn)) return false;
  delay(3);  // Allow the oscillator to start before enabling the RGBC ADC.
  return writeRegister(kEnable, kPowerOn | kEnableAdc);
}

uint8_t BallSensor::probeAddress() {
  wire_.beginTransmission(kAddress);
  return wire_.endTransmission();
}

bool BallSensor::readId(uint8_t& id) {
  return readRegisters(kCommand | kId, &id, 1);
}

BallSensor::Reading BallSensor::read(RgbcSample& sample) {
  // Read status followed by clear, red, green and blue in register order.
  uint8_t bytes[9];
  if (!readRegisters(kCommand | kAutoIncrement | kStatus, bytes, sizeof(bytes))) return Reading::BusError;
  if (!(bytes[0] & kDataValid)) return Reading::NotReady;
  sample = {word(bytes + 3), word(bytes + 5), word(bytes + 7), word(bytes + 1)};
  return Reading::Sample;
}

bool BallSensor::writeRegister(uint8_t reg, uint8_t value) {
  wire_.beginTransmission(kAddress);
  wire_.write(kCommand | reg);
  wire_.write(value);
  return wire_.endTransmission() == 0;
}

bool BallSensor::readRegisters(uint8_t command, uint8_t* bytes, size_t count) {
  wire_.beginTransmission(kAddress);
  wire_.write(command);
  if (wire_.endTransmission(false) != 0) return false;
  if (wire_.requestFrom(kAddress, count, true) != count) return false;
  for (size_t i = 0; i < count; ++i) bytes[i] = uint8_t(wire_.read());
  return true;
}

}  // namespace ballpoint
