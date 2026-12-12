#include <Arduino.h>

#include <stdio.h>
#include <string.h>

#include "motion.h"
#include "rollsign_config.h"

using namespace rollsign;

namespace {

constexpr uint8_t kIndexPin = PIN_PA6;
constexpr uint8_t kPitchPin = PIN_PA7;
constexpr uint8_t kHomePin = PIN_PA3;

struct OpticalInput {
  uint8_t activeLevel;
  bool active = false;
  bool rawActive = false;
  uint32_t changedAt = 0;

  explicit OpticalInput(uint8_t level) : activeLevel(level) {}

  void begin(uint8_t pin) {
    pinMode(pin, INPUT_PULLUP);
    active = rawActive = digitalRead(pin) == activeLevel;
  }

  bool sample(uint8_t pin, uint32_t now) {
    const bool asserted = digitalRead(pin) == activeLevel;
    if (asserted != rawActive) {
      rawActive = asserted;
      changedAt = now;
    }
    if (active == rawActive || now - changedAt < kSensorFilterUs) return false;
    active = rawActive;
    return active;
  }
};

struct Motor {
  uint8_t pwmPin;
  uint8_t fixedPin;
  uint8_t sensePin;
  int16_t output;
  uint16_t current;

  void apply(int16_t duty) {
    if (output == duty) return;
    if (duty <= 0) {
      if (output > 0) digitalWrite(pwmPin, HIGH);  // Leave hardware PWM in brake.
      const uint8_t mask = digitalPinToBitMask(pwmPin) | digitalPinToBitMask(fixedPin);
      if (duty == 0) PORTB.OUTSET = mask;  // Brake.
      else PORTB.OUTCLR = mask;           // Coast.
    } else {
      // IN1=PWM and IN2=1 alternates winding (LOW) with low-side brake (HIGH).
      digitalWrite(fixedPin, HIGH);
      analogWrite(pwmPin, 255 - duty);
    }
    output = duty;
  }

  void begin() {
    pinMode(pwmPin, OUTPUT);
    pinMode(fixedPin, OUTPUT);
    pinMode(sensePin, INPUT);
    apply(-1);
  }
};

// The ATtiny1614 variant's default TCA0 routing puts WO0 on PB0 and WO1 on PB1.
Motor forwardMotor{PIN_PB0, PIN_PB2, PIN_PA4, 0, 0};
Motor reverseMotor{PIN_PB1, PIN_PB3, PIN_PA5, 0, 0};
OpticalInput indexInput(LOW), pitchInput(LOW), homeInput(HIGH);
Motion motion(kLastPosition);
int16_t tensionIntegral = 0;
uint8_t brakeFraction = 0;
int16_t tensionDuty = 0;
uint32_t lastCurrentAt = 0;
State previousState = State::Unhomed;
char command[24];
uint8_t commandSize = 0;
bool invalidLine = false;
char response[112];
uint8_t responseSent = 0;

void updateMotors(uint32_t now) {
  const State state = motion.state();
  const bool modeChanged = state != previousState;
  previousState = state;
  if (modeChanged) {
    tensionIntegral = 0;
    brakeFraction = 0;
    tensionDuty = 0;
  }

  const bool sampleCurrent = now - lastCurrentAt >= kCurrentIntervalMs;
  if (sampleCurrent) {
    lastCurrentAt = now;
    forwardMotor.current = analogRead(forwardMotor.sensePin);
    reverseMotor.current = analogRead(reverseMotor.sensePin);
  }

  if (state == State::Unhomed || state == State::Fault || state == State::Turning) {
    const int16_t duty = state == State::Turning ? 0 : -1;
    forwardMotor.apply(duty);
    reverseMotor.apply(duty);
    return;
  }

  const bool forward = motion.direction() == Direction::Forward;
  Motor& winding = forward ? forwardMotor : reverseMotor;
  Motor& unwinding = forward ? reverseMotor : forwardMotor;
  const bool holding = state == State::Holding;
  if (sampleCurrent && !modeChanged) {
    const int16_t target = holding ? kHoldTension : kTravelTension;
    const int16_t error = target - static_cast<int16_t>(unwinding.current);
    tensionIntegral = constrain(tensionIntegral + error, -256 * kTensionIntegralScale,
                                kMaxTensionDuty * kTensionIntegralScale);
    tensionDuty = tensionIntegral / kTensionIntegralScale;
    if (tensionDuty < 0) {
      // A back-driven motor can produce too much current even at full brake.
      // Below that point, time-share brake and coast to reduce average torque.
      const uint16_t fraction = brakeFraction + 256 + tensionDuty;
      brakeFraction = static_cast<uint8_t>(fraction);
      tensionDuty = fraction >= 256 ? 0 : -1;
    }
  }

  unwinding.apply(tensionDuty);
  winding.apply(holding ? 0 : (state == State::Moving ? kDriveDuty : kHomeDuty));
}

PGM_P stateName(State state) {
  switch (state) {
    case State::Unhomed: return PSTR("UNHOMED");
    case State::SeekLimit: return PSTR("SEEK_LIMIT");
    case State::LeaveLimit: return PSTR("LEAVE_LIMIT");
    case State::FindHome: return PSTR("FIND_HOME");
    case State::Moving: return PSTR("MOVING");
    case State::Turning: return PSTR("TURNING");
    case State::Holding: return PSTR("HOLDING");
    case State::Fault: return PSTR("FAULT");
  }
  return PSTR("UNKNOWN");
}

PGM_P faultName(Fault fault) {
  switch (fault) {
    case Fault::None: return PSTR("NONE");
    case Fault::Stall: return PSTR("STALL");
    case Fault::Timeout: return PSTR("TIMEOUT");
    case Fault::UnexpectedLimit: return PSTR("HOME_LIMIT");
    case Fault::LimitStuck: return PSTR("LIMIT_STUCK");
    case Fault::HomeMark: return PSTR("HOME_MARK");
    case Fault::Index: return PSTR("INDEX");
    case Fault::ScreenMissing: return PSTR("SCREEN_MISSING");
    case Fault::Drift: return PSTR("DRIFT");
  }
  return PSTR("UNKNOWN");
}

PGM_P resultText(Result result) {
  switch (result) {
    case Result::Ok: return PSTR("OK\r\n");
    case Result::Busy: return PSTR("ERR BUSY\r\n");
    case Result::NeedHome: return PSTR("ERR NEED_HOME\r\n");
    case Result::Range: return PSTR("ERR RANGE\r\n");
    case Result::Unconfigured: return PSTR("ERR UNCONFIGURED\r\n");
  }
  return PSTR("ERR UNKNOWN\r\n");
}

bool parseOrdinal(const char* value, int16_t& ordinal) {
  if (!*value) return false;
  ordinal = 0;
  for (; *value; ++value) {
    if (*value < '0' || *value > '9') return false;
    const int16_t digit = *value - '0';
    if (ordinal > (INT16_MAX - digit) / 10) return false;
    ordinal = ordinal * 10 + digit;
  }
  return true;
}

void runCommand(uint32_t now) {
  if (invalidLine) {
    strcpy_P(response, PSTR("ERR LINE\r\n"));
  } else if (strcmp_P(command, PSTR("STATUS")) == 0) {
    snprintf_P(response, sizeof(response), PSTR("STATE %S POS %d SCREEN %d HOME %u ADC %u %u FAULT %S\r\n"),
               stateName(motion.state()), motion.position(), motion.screen(), static_cast<unsigned>(homeInput.active),
               forwardMotor.current, reverseMotor.current, faultName(motion.fault()));
  } else if (strcmp_P(command, PSTR("STOP")) == 0) {
    motion.stop();
    strcpy_P(response, resultText(Result::Ok));
  } else if (strcmp_P(command, PSTR("HOME")) == 0) {
    strcpy_P(response, resultText(motion.home(now, homeInput.active)));
  } else {
    const bool screen = strncmp_P(command, PSTR("SCREEN "), 7) == 0;
    const bool position = strncmp_P(command, PSTR("POS "), 4) == 0;
    int16_t ordinal;
    if (!screen && !position) {
      strcpy_P(response, PSTR("ERR COMMAND\r\n"));
    } else if (!parseOrdinal(command + (screen ? 7 : 4), ordinal)) {
      strcpy_P(response, PSTR("ERR ARGUMENT\r\n"));
    } else {
      strcpy_P(response, resultText(motion.go(now, screen ? Target::Screen : Target::Position, ordinal)));
    }
  }
  responseSent = 0;
}

void serviceSerial(uint32_t now) {
  // Bound UART work so even a busy terminal cannot block sensor polling.
  for (uint8_t i = 0; i < 8 && response[responseSent] && Serial.availableForWrite(); ++i) {
    Serial.write(response[responseSent++]);
  }
  if (response[responseSent]) return;

  for (uint8_t i = 0; i < 8 && Serial.available(); ++i) {
    const int c = Serial.read();
    if (c == '\r' || c == '\n') {
      if (!invalidLine && commandSize == 0) continue;
      command[commandSize] = '\0';
      runCommand(now);
      commandSize = 0;
      invalidLine = false;
      return;
    }
    if (invalidLine) continue;
    if (c < ' ' || c > '~' || commandSize == sizeof(command) - 1) {
      invalidLine = true;
    } else {
      command[commandSize++] = static_cast<char>(c);
    }
  }
}

}  // namespace

void setup() {
  forwardMotor.begin();
  reverseMotor.begin();
  homeInput.begin(kHomePin);
  pitchInput.begin(kPitchPin);
  indexInput.begin(kIndexPin);
  analogReference(DEFAULT);
  Serial.swap(1);  // PA1 TX, PA2 RX
  Serial.begin(kBaud);
}

void loop() {
  const uint32_t nowUs = micros();
  const uint32_t nowMs = millis();
  homeInput.sample(kHomePin, nowUs);
  const bool pitchEntered = pitchInput.sample(kPitchPin, nowUs);
  const bool indexEntered = indexInput.sample(kIndexPin, nowUs);
  motion.update(nowMs, {homeInput.active, pitchInput.active, pitchEntered, indexInput.active, indexEntered});
  updateMotors(nowMs);
  serviceSerial(nowMs);
}
