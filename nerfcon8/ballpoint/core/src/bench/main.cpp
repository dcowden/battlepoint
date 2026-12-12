#include <Arduino.h>
#include <ArduinoLog.h>
#include <FastLED.h>
#include <Wire.h>
#include <stdlib.h>
#include <string.h>

#include "../ball_passage.h"
#include "../ball_sensor.h"
#include "../conveyor_motor.h"
#include "../conveyor_speed.h"
#include "switch_proximity.h"

namespace {

using namespace ballpoint;

constexpr uint8_t kMotorPwmPin = 25;
constexpr uint8_t kPotPin = 34;
constexpr uint8_t kRedSwitchPin = 27;
constexpr uint8_t kSdaPin = 21;
constexpr uint8_t kSclPin = 22;
constexpr uint8_t kSensorLedPin = 26;
constexpr uint8_t kBallIndicatorPin = 23;
constexpr uint8_t kBallIndicatorBrightness = 64;
constexpr uint16_t kBallClearEnter = 50;
constexpr uint16_t kBallClearExit = 48;
constexpr float kMinimumConveyorDuty = 0.25f;  // 25% at the low end of the pot while running.
constexpr uint16_t kPotRawMin = 0;
constexpr uint16_t kPotRawMax = 4095;
constexpr uint32_t kPotIntervalMs = 20;
constexpr uint32_t kSensorRetryMs = 1000;
constexpr uint32_t kBallIndicatorMs = 150;
constexpr uint8_t kLightSettlingSamples = 2;

static_assert(kMinimumConveyorDuty >= 0.0f && kMinimumConveyorDuty <= 1.0f, "Duty must be in [0, 1]");
static_assert(kPotRawMin < kPotRawMax && kPotRawMax <= 4095, "Invalid ADC endpoints");

bool switchPressed(uint8_t pin) { return digitalRead(pin) == LOW; }

SwitchProximity redSwitch(kRedSwitchPin, Team::Red, switchPressed);
Proximity* const proximitySources[]{&redSwitch};
CombinedProximity proximity(proximitySources);
ConveyorMotor motor(kMotorPwmPin);
BallSensor sensor(Wire);
BallPassageDetector detector;
CRGB ballIndicator[1];
bool motorReady = false;
bool conveyorEnabled = true;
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

void updateMotor(Proximity& input, uint32_t now) {
  occupancy = input.poll(now);
  const bool shouldRun = motorReady && conveyorEnabled && occupancy.occupied();
  duty = shouldRun ? conveyorDutyForPot(potRaw, kPotRawMin, kPotRawMax, kMinimumConveyorDuty) : 0.0f;
  motor.setDuty(duty);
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
  } else {
    Log.infoln("Commands: RUN, STOP, STATUS, I2C, RAW ON, RAW OFF, LIGHT ON, LIGHT OFF, THRESHOLDS <enter> <exit>");
  }
}

void pollTerminal() {
  static char line[32];
  static size_t size = 0;
  static bool discard = false;
  for (unsigned i = 0; i < 32 && Serial.available(); ++i) {
    const int next = Serial.read();
    if (next == '\r' || next == '\n') {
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
}

}  // namespace

void setup() {
  detector.setThresholds(kBallClearEnter, kBallClearExit);
  motorReady = motor.begin();
  pinMode(kRedSwitchPin, INPUT_PULLUP);
  pinMode(kSensorLedPin, OUTPUT_OPEN_DRAIN | PULLUP);
  setSensorLight(true);
  FastLED.addLeds<NEOPIXEL, kBallIndicatorPin>(ballIndicator, 1);
  FastLED.setBrightness(kBallIndicatorBrightness);
  showBallIndicator(CRGB::Black);
  Serial.begin(115200);
  Log.begin(LOG_LEVEL_INFO, &Serial, true);
  Log.infoln("Ballpoint conveyor bench. Hold the switch to run. Type STATUS for occupancy.");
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
