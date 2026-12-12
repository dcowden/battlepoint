#pragma once

#include <stdint.h>

namespace ballpoint {

// DRV8833 IN1 is driven by PWM. IN2 is wired low for drive/coast operation.
class ConveyorMotor {
 public:
  explicit ConveyorMotor(uint8_t pwmPin) : pwmPin_(pwmPin) {}

  bool begin();
  void setDuty(float fraction);
  void stop() { setDuty(0.0f); }

 private:
  const uint8_t pwmPin_;
  bool ready_ = false;
  uint16_t dutyTicks_ = 0;
};

}  // namespace ballpoint
