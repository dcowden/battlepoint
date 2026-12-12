#include <Arduino.h>
#include <ArduinoLog.h>
#include <FastLED.h>
#include <PID_v1.h>
#include <Wire.h>
#include <esp_timer.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "../ball_passage.h"
#include "../ball_sensor.h"
#include "../conveyor_motor.h"
#include "../conveyor_speed.h"
#include "conveyor_step.h"
#include "switch_proximity.h"

namespace {

using namespace ballpoint;

constexpr uint8_t kMotorPwmPin = 25;
constexpr uint8_t kPotPin = 34;
constexpr uint8_t kEncoderPin = 35;
constexpr uint8_t kRedSwitchPin = 27;
constexpr uint8_t kSdaPin = 21;
constexpr uint8_t kSclPin = 22;
constexpr uint8_t kSensorLedPin = 26;
constexpr uint8_t kBallIndicatorPin = 23;
constexpr uint8_t kBallIndicatorBrightness = 64;
constexpr uint16_t kBallClearEnter = 50;
constexpr uint16_t kBallClearExit = 48;
constexpr double kSpeedKp = 0.0015;
constexpr double kSpeedKi = 0.0;
constexpr double kSpeedKd = 0.0;
constexpr uint32_t kSpeedPidIntervalMs = 20;
constexpr uint32_t kMinEncoderIntervalUs = 2000;  // Reject edges much faster than the 175 RPM motor.
constexpr uint16_t kPotRawMin = 0;
constexpr uint16_t kPotRawMax = 4095;
constexpr uint32_t kPotIntervalMs = 20;
constexpr uint32_t kSensorRetryMs = 1000;
constexpr uint32_t kBallIndicatorMs = 150;
constexpr uint8_t kLightSettlingSamples = 2;

static_assert(kPotRawMin < kPotRawMax && kPotRawMax <= 4095, "Invalid ADC endpoints");

bool switchPressed(uint8_t pin) { return digitalRead(pin) == LOW; }

SwitchProximity redSwitch(kRedSwitchPin, Team::Red, switchPressed);
Proximity* const proximitySources[]{&redSwitch};
CombinedProximity proximity(proximitySources);
ConveyorMotor motor(kMotorPwmPin);
ConveyorRun conveyorRun;
ConveyorStep conveyorStep;
ConveyorState conveyorState = ConveyorState::Stopped;
portMUX_TYPE encoderMux = portMUX_INITIALIZER_UNLOCKED;
ConveyorPulseFilter encoderPulseFilter;
volatile ConveyorEncoderReading encoderFeedback{};
ConveyorEncoderReading lastEncoderReading{};
double targetRpm = 0.0;
double measuredRpm = 0.0;
double dutyCorrection = 0.0;
PID speedPid(&measuredRpm, &dutyCorrection, &targetRpm, kSpeedKp, kSpeedKi, kSpeedKd, DIRECT);
BallSensor sensor(Wire);
BallPassageDetector detector;
CRGB ballIndicator[1];
bool motorReady = false;
bool conveyorEnabled = true;
bool waitForSwitchRelease = false;
bool busReady = false;
bool sensorReady = false;
bool haveSample = false;
bool streamSamples = false;
bool sensorLightOn = true;
bool ballIndicatorOn = false;
uint8_t samplesUntilSettled = 0;
uint32_t lastPotAt = 0;
uint32_t lastSensorAt = 0;
uint32_t lastBallAt = 0;
unsigned long ballCount = 0;
uint16_t potRaw = 0;
float duty = 0.0f;
TeamCounts occupancy{};
RgbcSample latest{};

uint16_t dutyPermille() { return uint16_t(duty * 1000.0f + 0.5f); }

const char* colorName(BallColor color) {
  switch (color) {
    case BallColor::Red: return "RED";
    case BallColor::Blue: return "BLUE";
    case BallColor::Yellow: return "GREEN";  // The bench's yellow-green reference ball.
    case BallColor::Unknown: return "UNKNOWN";
  }
  return "UNKNOWN";
}

CRGB indicatorColor(BallColor color) {
  switch (color) {
    case BallColor::Red: return CRGB::Red;
    case BallColor::Blue: return CRGB::Blue;
    case BallColor::Yellow: return CRGB::Green;  // Matches the bench's GREEN label.
    case BallColor::Unknown: return CRGB::White;
  }
  return CRGB::White;
}

void showBallIndicator(CRGB color) {
  ballIndicator[0] = color;
  FastLED.show();
}

void readPot() {
  uint32_t sum = 0;
  for (unsigned i = 0; i < 8; ++i) sum += analogRead(kPotPin);
  potRaw = uint16_t((sum + 4) / 8);
}

void IRAM_ATTR onEncoderTransition() {
  const uint64_t nowUs = esp_timer_get_time();
  const bool high = digitalRead(kEncoderPin) == HIGH;
  uint64_t risingUs;
  if (!encoderPulseFilter.update(high, nowUs, risingUs)) return;

  portENTER_CRITICAL_ISR(&encoderMux);
  const uint64_t previousEdgeUs = encoderFeedback.lastEdgeUs;
  const uint64_t intervalUs = risingUs - previousEdgeUs;
  if (previousEdgeUs == 0 || intervalUs >= kMinEncoderIntervalUs) {
    encoderFeedback.periodUs = previousEdgeUs != 0 && intervalUs < kConveyorFeedbackTimeoutUs
        ? uint32_t(intervalUs) : 0;
    encoderFeedback.lastEdgeUs = risingUs;
    ++encoderFeedback.count;
  }
  portEXIT_CRITICAL_ISR(&encoderMux);
}

const char* conveyorStateName(ConveyorState state) {
  switch (state) {
    case ConveyorState::Stopped: return "STOPPED";
    case ConveyorState::Starting: return "STARTING";
    case ConveyorState::Tracking: return "TRACKING";
    case ConveyorState::EncoderFault: return "ENCODER FAULT";
  }
  return "UNKNOWN";
}

void printStepResult(ConveyorStepEnd end, const ConveyorStepResult& result) {
  const char* reason = end == ConveyorStepEnd::Complete ? "COMPLETE" :
      end == ConveyorStepEnd::EncoderFault ? "ENCODER_FAULT" : "STOPPED";
  Serial.printf("STEP RESULT %s target=%.2f initial=%.2f min=%.2f peak=%.2f overshoot=%.2f samples=%u",
                reason, result.targetRpm, result.initialRpm, result.lowRpm, result.peakRpm,
                result.overshootRpm(), result.samples);
  if (end == ConveyorStepEnd::Complete && result.tailSamples != 0) {
    Serial.printf(" tail_mean=%.2f tail_error=%.2f tail_min=%.2f tail_max=%.2f",
                  result.tailMeanRpm(), result.tailMeanRpm() - result.targetRpm,
                  result.tailLowRpm, result.tailHighRpm);
  }
  Serial.println();
}

void updateMotor(Proximity& input, uint32_t now) {
  occupancy = input.poll(now);
  portENTER_CRITICAL(&encoderMux);
  lastEncoderReading = {encoderFeedback.count, encoderFeedback.lastEdgeUs, encoderFeedback.periodUs};
  portEXIT_CRITICAL(&encoderMux);
  const uint64_t nowUs = esp_timer_get_time();
  measuredRpm = conveyorMeasuredRpm(lastEncoderReading, nowUs);
  const bool held = occupancy.occupied();
  if (!held) waitForSwitchRelease = false;
  const bool wasTesting = conveyorStep.running();
  const bool wasDrivingStep = conveyorStep.driving();
  const bool enabled = motorReady && conveyorEnabled;
  ConveyorStepResult finished{};
  ConveyorStepEnd stepEnd = enabled ? conveyorStep.update(now, finished) :
      conveyorStep.abort(ConveyorStepEnd::Stopped, finished);
  if (wasTesting && !conveyorStep.running()) waitForSwitchRelease = held;

  const bool requested = enabled && (conveyorStep.running() ? conveyorStep.driving() :
                                      held && !waitForSwitchRelease);
  targetRpm = conveyorStep.running() ? (conveyorStep.driving() ? conveyorStep.targetRpm() : 0.0) :
      conveyorTargetRpm(potRaw, kPotRawMin, kPotRawMax);
  const ConveyorState next = conveyorRun.update(requested, nowUs, lastEncoderReading.count, measuredRpm > 0.0);
  const double nominalDuty = conveyorDriveDutyEstimate(targetRpm);
  duty = 0.0f;
  if (next == ConveyorState::Starting) {
    duty = float(conveyorStartupDuty(nominalDuty));
  } else if (next == ConveyorState::Tracking) {
    speedPid.SetOutputLimits(-nominalDuty, 1.0 - nominalDuty);
    if (conveyorState != ConveyorState::Tracking) {
      dutyCorrection = 0.0;
      speedPid.SetMode(AUTOMATIC);
    }
    speedPid.Compute();
    duty = float(constrain(nominalDuty + dutyCorrection, 0.0, 1.0));
  }
  motor.setDuty(duty);

  if (next != ConveyorState::Tracking && conveyorState == ConveyorState::Tracking) {
    speedPid.SetMode(MANUAL);
  }
  if (next == ConveyorState::EncoderFault && conveyorState != ConveyorState::EncoderFault) {
    Log.warningln(conveyorState == ConveyorState::Starting ?
        "Conveyor stopped: fewer than two usable encoder pulses at startup. Release the switch before retrying." :
        "Conveyor stopped: encoder feedback lost while running. Release the switch before retrying.");
    if (conveyorStep.driving()) {
      stepEnd = conveyorStep.abort(ConveyorStepEnd::EncoderFault, finished);
      waitForSwitchRelease = held;
    }
  }
  conveyorState = next;
  if (stepEnd != ConveyorStepEnd::None) printStepResult(stepEnd, finished);
  if (conveyorStep.driving() && (!wasDrivingStep || stepEnd == ConveyorStepEnd::Complete)) {
    Serial.printf("STEP INPUT %.2f RPM for %lu ms\n", conveyorStep.targetRpm(),
                  static_cast<unsigned long>(conveyorStep.durationMs()));
  }
  if (conveyorStep.sample(now, measuredRpm)) {
    Serial.printf("STEP DATA,%lu,%.2f,%.2f,%u,%s\n",
                  static_cast<unsigned long>(conveyorStep.traceMs(now)), targetRpm, measuredRpm,
                  unsigned(dutyPermille()), conveyorStateName(conveyorState));
  }
  if (wasTesting && !conveyorStep.running()) Serial.println("STEP DONE");
}

void setSensorLight(bool on) {
  if (on != sensorLightOn) {
    // Discard the in-progress passage and let the new lighting settle before rearming.
    detector.reset();
    samplesUntilSettled = kLightSettlingSamples;
    sensorLightOn = on;
  }
  digitalWrite(kSensorLedPin, on ? HIGH : LOW);  // Release the open drain for light on.
}

void updateSensor(uint32_t now) {
  if (!busReady) return;
  const uint32_t interval = sensorReady ? BallSensor::kSampleIntervalMs : kSensorRetryMs;
  if (now - lastSensorAt < interval) return;
  lastSensorAt = now;

  if (!sensorReady) {
    sensorReady = sensor.begin();
    if (sensorReady) Log.infoln("TCS34725 ready at I2C address 0x29");
    return;
  }

  const auto reading = sensor.read(latest);
  if (reading == BallSensor::Reading::BusError) {
    sensorReady = haveSample = false;
    detector.reset();
    Log.warningln("TCS34725 read failed, retrying");
    return;
  }
  if (reading == BallSensor::Reading::NotReady) return;

  haveSample = true;
  if (streamSamples) {
    Serial.printf("%lu,%u,%u,%u,%u,%u,%u\n", static_cast<unsigned long>(now), unsigned(potRaw),
                  unsigned(dutyPermille()), unsigned(latest.red), unsigned(latest.green),
                  unsigned(latest.blue), unsigned(latest.clear));
  }
  if (samplesUntilSettled != 0) {
    --samplesUntilSettled;
    return;
  }
  BallPassage passage{};
  if (detector.update(latest, passage)) {
    lastBallAt = now;
    ballIndicatorOn = true;
    showBallIndicator(indicatorColor(passage.color));
    const auto& sample = passage.sample;
    Log.infoln("BALL %u %u ms %s R=%d G=%d B=%d C=%d", ++ballCount, static_cast<unsigned long>(now),
               colorName(passage.color), int(sample.red), int(sample.green), int(sample.blue), int(sample.clear));
  }
}

void printStatus() {
  Log.infoln("Motor %s, pot ADC %d, PWM %d/1000", duty > 0.0f ? "RUNNING" : "OFF", int(potRaw), int(dutyPermille()));
  Serial.printf("Speed %s, target %.1f RPM, measured %.1f RPM, encoder edges %lu\n",
                conveyorStateName(conveyorState), targetRpm, measuredRpm,
                static_cast<unsigned long>(lastEncoderReading.count));
  Serial.printf("PID Kp=%.5g Ki=%.5g Kd=%.5g\n", speedPid.GetKp(), speedPid.GetKi(), speedPid.GetKd());
  Log.infoln("Proximity red=%u blue=%u, conveyor control %s", static_cast<unsigned long>(occupancy.red),
             static_cast<unsigned long>(occupancy.blue), conveyorEnabled ? "ENABLED" : "DISABLED");
  Log.infoln("Sensor light %s", sensorLightOn ? "ON" : "OFF");
  Log.infoln("Clear enter=%d exit=%d, passages=%u", int(detector.enterThreshold()), int(detector.exitThreshold()), ballCount);
  if (haveSample) {
    Log.infoln("TCS34725 R=%d G=%d B=%d C=%d", int(latest.red), int(latest.green), int(latest.blue), int(latest.clear));
  } else {
    Log.warningln("Waiting for a TCS34725 sample");
  }
}

void setThresholds(const char* args) {
  char* end;
  const long enter = strtol(args, &end, 10);
  if (end != args && *end == ' ') {
    const char* exitArg = end + 1;
    const long exit = strtol(exitArg, &end, 10);
    if (end != exitArg && *end == '\0' && detector.setThresholds(enter, exit)) {
      Log.infoln("Clear enter=%d exit=%d, waiting for empty chute", int(enter), int(exit));
      return;
    }
  }
  Log.warningln("Use THRESHOLDS <enter> <exit>, with 0 <= exit < enter < %d", int(BallSensor::kSaturationCount));
}

void diagnoseI2c() {
  if (!busReady) {
    Log.errorln("I2C bus initialization failed");
    return;
  }

  Log.infoln("I2C idle SDA=%d SCL=%d", int(digitalRead(kSdaPin)), int(digitalRead(kSclPin)));
  const uint8_t result = sensor.probeAddress();
  if (result != 0) {
    Log.warningln("I2C 0x29 probe failed (Wire error %d)", int(result));
    return;
  }

  uint8_t id = 0;
  if (sensor.readId(id)) {
    Serial.printf("I2C 0x29 ACK, sensor ID=0x%02X (%s)\n", unsigned(id),
                  BallSensor::supportsId(id) ? "supported" : "unsupported");
  } else {
    Log.warningln("I2C 0x29 ACK, but the sensor ID read failed");
  }
}

void startSpeedTest(const char* args) {
  if (!motorReady || !conveyorEnabled) {
    Log.warningln("Conveyor drive disabled. Use RUN before a speed test.");
    return;
  }
  if (conveyorStep.running()) {
    Log.warningln("Speed test already running. Send STOP to cancel it.");
    return;
  }

  const uint32_t now = millis();
  bool started;
  if (args == nullptr) {
    started = conveyorStep.startTune(now);
  } else {
    double rpm;
    long durationMs;
    char extra;
    started = sscanf(args, "%lf %ld %c", &rpm, &durationMs, &extra) == 2 &&
        durationMs >= 0 && conveyorStep.start(rpm, uint32_t(durationMs), now);
  }
  if (!started) {
    Log.warningln("Use STEP <rpm> <ms> with 6.7 to 175 RPM and 1000 to 20000 ms");
    return;
  }
  Serial.printf("STEP TRACE %s Kp=%.5g Ki=%.5g Kd=%.5g\n", args ? "SINGLE" : "AUTOTUNE",
                speedPid.GetKp(), speedPid.GetKi(), speedPid.GetKd());
  Serial.println("STEP COLUMNS,ms,target_rpm,measured_rpm,pwm_permille,state");
}

void handleCommand(const char* line) {
  if (strcmp(line, "RUN") == 0) {
    if (!motorReady) {
      Log.errorln("PWM initialization failed");
      return;
    }
    conveyorEnabled = true;
    updateMotor(proximity, millis());
    printStatus();
  } else if (strcmp(line, "STOP") == 0) {
    conveyorEnabled = false;
    updateMotor(proximity, millis());
    Log.infoln("Motor OFF. Type RUN to re-enable proximity control.");
  } else if (strcmp(line, "STATUS") == 0) {
    printStatus();
  } else if (strcmp(line, "AUTOTUNE") == 0) {
    startSpeedTest(nullptr);
  } else if (strncmp(line, "STEP ", 5) == 0) {
    startSpeedTest(line + 5);
  } else if (strcmp(line, "I2C") == 0) {
    diagnoseI2c();
  } else if (strcmp(line, "RAW ON") == 0) {
    Serial.println("ms,pot_adc,pwm_permille,red,green,blue,clear");
    streamSamples = true;
  } else if (strcmp(line, "RAW OFF") == 0) {
    streamSamples = false;
    Log.infoln("Raw sample streaming OFF");
  } else if (strcmp(line, "LIGHT ON") == 0 || strcmp(line, "LIGHT OFF") == 0) {
    setSensorLight(strcmp(line, "LIGHT ON") == 0);
    Log.infoln("Sensor light %s", sensorLightOn ? "ON" : "OFF");
  } else if (strncmp(line, "THRESHOLDS ", 11) == 0) {
    setThresholds(line + 11);
  } else if (strncmp(line, "PID ", 4) == 0) {
    if (conveyorStep.running()) {
      Log.warningln("Wait for STEP DONE before changing PID gains");
      return;
    }
    double kp, ki, kd;
    char extra;
    if (sscanf(line + 4, "%lf %lf %lf %c", &kp, &ki, &kd, &extra) == 3 &&
        isfinite(kp) && isfinite(ki) && isfinite(kd) &&
        kp >= 0.0 && ki >= 0.0 && kd >= 0.0 && kp <= 10.0 && ki <= 10.0 && kd <= 10.0) {
      speedPid.SetTunings(kp, ki, kd);
      printStatus();
    } else {
      Log.warningln("Use PID <kp> <ki> <kd> with gains between 0 and 10");
    }
  } else {
    Log.infoln("Commands: Q (no Enter), RUN, STOP, STATUS, STEP <rpm> <ms>, AUTOTUNE, PID <kp> <ki> <kd>, I2C, RAW ON, RAW OFF, LIGHT ON, LIGHT OFF, THRESHOLDS <enter> <exit>");
  }
}

void pollTerminal() {
  static char line[32];
  static size_t size = 0;
  static bool discard = false;
  bool quickStatusRequested = false;
  for (unsigned i = 0; i < 32 && Serial.available(); ++i) {
    const int next = Serial.read();
    if (!discard && size == 0 && (next == 'q' || next == 'Q')) {
      quickStatusRequested = true;
    } else if (next == '\r' || next == '\n') {
      if (discard) {
        Log.warningln("Invalid command line");
      } else if (size) {
        line[size] = '\0';
        handleCommand(line);
      }
      size = 0;
      discard = false;
    } else if (next < ' ' || next > '~' || size == sizeof(line) - 1) {
      discard = true;
    } else if (!discard) {
      line[size++] = char(next);
    }
  }
  if (quickStatusRequested) printStatus();
}

}  // namespace

void setup() {
  detector.setThresholds(kBallClearEnter, kBallClearExit);
  motorReady = motor.begin();
  speedPid.SetSampleTime(kSpeedPidIntervalMs);
  pinMode(kEncoderPin, INPUT);
  encoderPulseFilter.begin(digitalRead(kEncoderPin) == HIGH, esp_timer_get_time());
  attachInterrupt(digitalPinToInterrupt(kEncoderPin), onEncoderTransition, CHANGE);
  pinMode(kRedSwitchPin, INPUT_PULLUP);
  pinMode(kSensorLedPin, OUTPUT_OPEN_DRAIN | PULLUP);
  setSensorLight(true);
  FastLED.addLeds<NEOPIXEL, kBallIndicatorPin>(ballIndicator, 1);
  FastLED.setBrightness(kBallIndicatorBrightness);
  showBallIndicator(CRGB::Black);
  Serial.begin(115200);
  Log.begin(LOG_LEVEL_INFO, &Serial, true);
  Log.infoln("Ballpoint conveyor bench. Hold the switch to run. Press Q for status.");
  if (!motorReady) Log.errorln("PWM initialization failed");

  pinMode(kPotPin, INPUT);
  analogReadResolution(12);
  analogSetPinAttenuation(kPotPin, ADC_11db);
  readPot();

  busReady = Wire.begin(kSdaPin, kSclPin, 100000);
  if (busReady) {
    Wire.setTimeOut(5);
    sensorReady = sensor.begin();
  }
  lastSensorAt = millis();
  if (sensorReady) Log.infoln("TCS34725 ready at I2C address 0x29");
  else if (busReady) Log.warningln("TCS34725 unavailable, retrying");
  else Log.errorln("I2C initialization failed");
}

void loop() {
  pollTerminal();
  const uint32_t now = millis();
  if (ballIndicatorOn && now - lastBallAt >= kBallIndicatorMs) {
    showBallIndicator(CRGB::Black);
    ballIndicatorOn = false;
  }
  if (now - lastPotAt >= kPotIntervalMs) {
    lastPotAt = now;
    readPot();
  }
  updateMotor(proximity, now);
  updateSensor(now);
  delay(1);
}
