#include "conveyor_motor.h"

#include <Arduino.h>

namespace ballpoint {
namespace {

constexpr uint8_t kPwmChannel = 0;
constexpr uint32_t kPwmFrequency = 20000;
constexpr uint8_t kPwmBits = 10;
constexpr uint16_t kFullDuty = (1u << kPwmBits) - 1;

}  // namespace

bool ConveyorMotor::begin() {
  if (ready_) return true;
  pinMode(pwmPin_, OUTPUT);
  digitalWrite(pwmPin_, LOW);
  if (ledcSetup(kPwmChannel, kPwmFrequency, kPwmBits) == 0) return false;
  ledcWrite(kPwmChannel, 0);
  ledcAttachPin(pwmPin_, kPwmChannel);
  ready_ = true;
  return true;
}

void ConveyorMotor::setDuty(float fraction) {
  if (!ready_) return;
  const float duty = constrain(fraction, 0.0f, 1.0f);
  const auto ticks = static_cast<uint16_t>(duty * kFullDuty + 0.5f);
  if (ticks == dutyTicks_) return;
  ledcWrite(kPwmChannel, ticks);
  dutyTicks_ = ticks;
}

}  // namespace ballpoint
