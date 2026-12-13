#include <Adafruit_NeoPixel.h>
#include <Adafruit_TinyUSB.h>
#include <Bounce2.h>
#include <Wire.h>
#include <math.h>

#include "tile_inputs.h"
#include "tile_radio.h"

namespace {

using namespace ballpoint;

static_assert(BALLPOINT_TILE_NUMBER > 0 && BALLPOINT_TILE_NUMBER <= kMaxTileNumber,
              "Choose a Ballpoint tile number from 1 to 99");
constexpr uint8_t kTileNumber = BALLPOINT_TILE_NUMBER;
constexpr bool kPositiveZIsBlue = true;
#if defined(NICENANO)
constexpr uint8_t kLedPin = 17;         // P0.17
constexpr uint8_t kBlueSwitchPin = 20;  // P0.20
constexpr uint8_t kRedSwitchPin = 32;   // P1.00
constexpr uint8_t kSdaPin = 22;         // P0.22
constexpr uint8_t kSclPin = 24;         // P0.24
#elif defined(SEEED_XIAO_NRF52840)
constexpr uint8_t kLedPin = D2;
constexpr uint8_t kBlueSwitchPin = D0;
constexpr uint8_t kRedSwitchPin = D1;
constexpr uint8_t kSdaPin = PIN_WIRE_SDA;  // D4
constexpr uint8_t kSclPin = PIN_WIRE_SCL;  // D5
#else
#error "Select the nice_nano or seeed_xiao_nrf52840 board environment."
#endif
constexpr uint8_t kMagnetometerAddress = 0x2C;
constexpr uint16_t kSwitchDebounceMs = 20;
constexpr uint32_t kBaselineMs = 1000;
constexpr uint32_t kSensorTimeoutMs = 250;
constexpr uint32_t kSensorRetryMs = 1000;

Adafruit_NeoPixel led(1, kLedPin, NEO_GRB + NEO_KHZ800);
Bounce redSwitch;
Bounce blueSwitch;
alignas(4) RadioPayload txPayload;
bool radioReady = false;

bool magnetometerPresent = false;
bool sensorConfigured = false;
bool baselineStarted = false;
bool calibrated = false;
bool filterStarted = false;
bool occupied = false;
uint32_t calibrationStart = 0;
uint32_t lastSample = 0;
uint32_t lastConfigureAttempt = 0;
float baseX = 0, baseY = 0, baseZ = 0;
float filteredZ = 0, filteredMagnitude = 0;

bool writeSensorRegister(uint8_t address, uint8_t value) {
  Wire.beginTransmission(kMagnetometerAddress);
  Wire.write(address);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

bool configureSensor() {
  return writeSensorRegister(0x0A, 0xCF) && writeSensorRegister(0x0B, 0x08);
}

bool readSensor(int16_t (&sample)[3]) {
  Wire.beginTransmission(kMagnetometerAddress);
  Wire.write(0x01);
  if (Wire.endTransmission(false) != 0 || Wire.requestFrom(kMagnetometerAddress, 6) != 6) return false;

  for (auto& axis : sample) {
    const uint16_t low = Wire.read();
    const uint16_t high = Wire.read();
    axis = int16_t((high << 8) | low);
  }
  return true;
}

void setLed(uint8_t red, uint8_t green, uint8_t blue) {
  const uint32_t color = led.Color(red, green, blue);
  static uint32_t lastColor = UINT32_MAX;
  if (color == lastColor) return;
  lastColor = color;
  led.setPixelColor(0, color);
  led.show();
}

void updateSensor(uint32_t now, TileReading& reading) {
  if (!sensorConfigured && now - lastConfigureAttempt >= kSensorRetryMs) {
    lastConfigureAttempt = now;
    sensorConfigured = configureSensor();
  }

  int16_t sample[3];
  if (!sensorConfigured || !readSensor(sample)) {
    if (now - lastSample >= kSensorTimeoutMs) {
      if (sensorConfigured) lastConfigureAttempt = now;
      sensorConfigured = false;
      baselineStarted = false;
      filterStarted = false;
      occupied = false;
      reading = {TileState::Unavailable, 0};
    }
    return;
  }
  lastSample = now;

  if (!calibrated) {
    if (!baselineStarted) {
      calibrationStart = now;
      baselineStarted = true;
      baseX = sample[0];
      baseY = sample[1];
      baseZ = sample[2];
    } else {
      baseX += 0.05f * (sample[0] - baseX);
      baseY += 0.05f * (sample[1] - baseY);
      baseZ += 0.05f * (sample[2] - baseZ);
    }
    calibrated = now - calibrationStart >= kBaselineMs;
    return;
  }

  const float dx = sample[0] - baseX;
  const float dy = sample[1] - baseY;
  const float dz = sample[2] - baseZ;
  const float magnitude = sqrtf(dx * dx + dy * dy + dz * dz);
  if (!filterStarted) {
    filteredZ = dz;
    filteredMagnitude = magnitude;
    filterStarted = true;
  } else {
    filteredZ += 0.10f * (dz - filteredZ);
    filteredMagnitude += 0.10f * (magnitude - filteredMagnitude);
  }

  if (occupied) {
    if (filteredMagnitude <= 300.0f) occupied = false;
  } else {
    if (filteredMagnitude >= 400.0f) occupied = true;
  }

  if (!occupied) {
    reading = {TileState::Empty, 0};
    return;
  }

  reading.state = ((filteredZ >= 0.0f) == kPositiveZIsBlue) ? TileState::Blue : TileState::Red;
  reading.strength = filteredMagnitude >= kMaxStrength ? kMaxStrength : uint16_t(filteredMagnitude + 0.5f);
}

void showReading(const TileReading& reading) {
  if (reading.strength != 0) {
    if (filteredMagnitude >= 1100.0f) setLed(0, 180, 0);
    else setLed(255, 180, 0);
    return;
  }
  switch (reading.state) {
    case TileState::Red: setLed(255, 0, 0); break;
    case TileState::Blue: setLed(0, 0, 255); break;
    case TileState::Both: setLed(180, 0, 180); break;
    case TileState::Empty: setLed(magnetometerPresent ? 255 : 0, 0, 0); break;
    case TileState::Unavailable: setLed(0, 0, 0); break;
  }
}

void sendReport(const TileReport& report) {
  if (!radioReady || NRF_RADIO->STATE != RADIO_STATE_STATE_Disabled || !encodeRadio(report, txPayload)) return;
  NRF_RADIO->EVENTS_DISABLED = 0;
  __DMB();
  NRF_RADIO->TASKS_TXEN = 1;

  // The packet is under 0.4 ms on air. Bound the wait if the radio fails to finish.
  for (unsigned i = 0; i < 200 && !NRF_RADIO->EVENTS_DISABLED; ++i) delayMicroseconds(10);
  if (!NRF_RADIO->EVENTS_DISABLED) NRF_RADIO->TASKS_DISABLE = 1;
}

}  // namespace

void setup() {
  Serial.begin(115200);
  led.begin();
  led.setBrightness(64);
  setLed(0, 0, 0);
  redSwitch.attach(kRedSwitchPin, INPUT_PULLUP);
  redSwitch.interval(kSwitchDebounceMs);
  blueSwitch.attach(kBlueSwitchPin, INPUT_PULLUP);
  blueSwitch.interval(kSwitchDebounceMs);
  Wire.setPins(kSdaPin, kSclPin);
  Wire.begin();
  lastConfigureAttempt = lastSample = millis();
  magnetometerPresent = sensorConfigured = configureSensor();
  if (!magnetometerPresent) Wire.end();
  randomSeed(NRF_FICR->DEVICEID[0] ^ kTileNumber);

  radioReady = configureTileRadio();
  if (radioReady) {
    NRF_RADIO->TXPOWER = RADIO_TXPOWER_TXPOWER_Pos8dBm;
    NRF_RADIO->PACKETPTR = reinterpret_cast<uint32_t>(&txPayload);
    NRF_RADIO->SHORTS = RADIO_SHORTS_READY_START_Msk | RADIO_SHORTS_END_DISABLE_Msk;
  }
  Serial.printf("Ballpoint CS-%02u radio %s, %s\n", unsigned(kTileNumber),
                radioReady ? "ready" : "clock failed",
                magnetometerPresent ? "switches and magnetometer" : "switch-only mode");
}

void loop() {
  static TileReport report{TileState::Unavailable, kTileNumber, "PT-UNK", 0};
  static TileReading magnet{magnetometerPresent ? TileState::Unavailable : TileState::Empty, 0};
  static uint32_t lastSend = 0;
  static uint32_t sendInterval = 0;
  const uint32_t now = millis();
  const TileState previous = report.state;
  redSwitch.update();
  blueSwitch.update();
  if (magnetometerPresent) updateSensor(now, magnet);
  const TileReading reading = resolveTileReading(redSwitch.read() == LOW, blueSwitch.read() == LOW, magnet);
  report.state = reading.state;
  report.strength = reading.strength;
  showReading(reading);

  if (report.state != previous) {
    sendReport(report);
    lastSend = now;
    sendInterval = 35 + random(65);
  } else if (now - lastSend >= sendInterval) {
    sendReport(report);
    lastSend = now;
    sendInterval = 2000 + random(501);
  }

  delay(10);
}
