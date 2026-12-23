#include <Arduino.h>
#include <ArduinoLog.h>
#include <FastLED.h>
#include <PID_v1.h>
#include <Wire.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "../ball_passage.h"
#include "../ball_sensor.h"
#include "../conveyor_motor.h"
#include "../conveyor_speed.h"
#include "conveyor_step.h"
#include "quick_status.h"
#include "stack_light.h"
#include "switch_proximity.h"

#if defined(BALLPOINT_BENCH_ESPNOW) || defined(BALLPOINT_GAME)
#include "../tile_inputs.h"
#endif
#ifdef BALLPOINT_GAME
#include <DFRobotDFPlayerMini.h>
#include <EEPROM.h>
#include "../ballpoint_game.h"
#include "../panel_inputs.h"
#include "game_audio.h"
#include "game_stack_light.h"
#include "receiver_settings.h"
#endif

namespace {

using namespace ballpoint;

constexpr uint8_t kMotorPwmPin = 25;
constexpr uint8_t kEncoderPin = 35;
constexpr uint8_t kRedSwitchPin = 27;
constexpr uint8_t kSdaPin = 21;
constexpr uint8_t kSclPin = 22;
constexpr uint8_t kSensorLedPin = 26;
constexpr uint8_t kBallIndicatorPin = 23;
constexpr uint8_t kBallIndicatorBrightness = 64;
constexpr uint8_t kStackLightPin = 18;
constexpr uint16_t kBallClearEnter = 50;
constexpr uint16_t kBallClearExit = 48;
constexpr double kSpeedKp = 0.0015;
constexpr double kSpeedKi = 0.0;
constexpr double kSpeedKd = 0.0;
constexpr uint32_t kSpeedPidIntervalMs = 20;
constexpr uint32_t kMinEncoderIntervalUs = 2000;  // Reject edges much faster than the 175 RPM motor.
#ifndef BALLPOINT_GAME
constexpr uint8_t kPotPin = 34;
constexpr uint16_t kPotRawMin = 0;
constexpr uint16_t kPotRawMax = 4095;
constexpr uint32_t kPotIntervalMs = 20;
static_assert(kPotRawMin < kPotRawMax && kPotRawMax <= 4095, "Invalid ADC endpoints");
#endif
constexpr uint32_t kSensorRetryMs = 1000;
constexpr uint32_t kBallIndicatorMs = 150;
constexpr uint8_t kLightSettlingSamples = 2;

bool switchPressed(uint8_t pin) { return digitalRead(pin) == LOW; }

SwitchProximity redSwitch(kRedSwitchPin, ballpoint::Team::Red, switchPressed);
Proximity* const proximitySources[]{&redSwitch};
CombinedProximity proximity(proximitySources);
ConveyorMotor motor(kMotorPwmPin);
ConveyorRun conveyorRun;
ConveyorStep conveyorStep;
QuickStatus quickStatus;
ConveyorState conveyorState = ConveyorState::Stopped;
portMUX_TYPE encoderMux = portMUX_INITIALIZER_UNLOCKED;
ConveyorPulseFilter encoderPulseFilter;
volatile ConveyorEncoderReading encoderFeedback{};
ConveyorEncoderReading lastEncoderReading{};
double targetRpm = 0.0;
double measuredRpm = 0.0;
double controlRpm = 0.0;
#ifdef BALLPOINT_GAME
ConveyorLowSpeedFeedback lowSpeedFeedback;
#endif
double dutyCorrection = 0.0;
PID speedPid(&controlRpm, &dutyCorrection, &targetRpm, kSpeedKp, kSpeedKi, kSpeedKd, DIRECT);
BallSensor sensor(Wire);
BallSensor::Gain sensorGain = BallSensor::Gain::X4;
BallPassageDetector detector;
CRGB ballIndicator[1];
CRGB stackLightPixels[kStackLightPixelCount];
StackLightSettings stackLight;
bool motorReady = false;
#ifdef BALLPOINT_GAME
constexpr uint8_t kScoreModuleId = 1;
constexpr uint8_t kSpeedTeamModuleId = 2;
constexpr uint32_t kPanelStartupMs = 500;
constexpr uint8_t kDfPlayerRxPin = 33;
constexpr uint8_t kDfPlayerTxPin = 32;
DfPlayerPlayback audioPlayback;
GameSounds gameSounds(audioPlayback);
EEPROMClass receiverEeprom("ballpoint");
ReceiverSettings receiverSettings;
bool eepromReady = false;
ColorAutotune colorAutotune;
bool colorAutotuning = false;
bool lampBeforeAutotune = true;
BallSensor::Gain gainBeforeAutotune = BallSensor::Gain::X4;
uint32_t colorLastSampleAt = 0;
constexpr double kColorAutotuneRpm = 75.0;
constexpr uint32_t kColorSampleTimeoutMs = 500;

BallpointConfig fallbackConfig() {
  const int8_t team = receiverSettings.fallbackTeam;
  return {team < 0 ? RED : team > 0 ? BLU : NEUTRAL, receiverSettings.fallbackMinRpm,
          receiverSettings.localSwitch != 0, receiverSettings.fallbackWin};
}

BallpointConfig activeConfig = fallbackConfig();
PanelInputs panelInputs(kSpeedTeamModuleId, false);
BallScoring scoring;
RoundStart roundStart;
GameStackLight gameStackLight(stackLightPixels);
ConveyorInputs gameInputs(activeConfig.team, activeConfig.localSwitchEnabled, false);
uint32_t panelStartedAt = 0;
bool havePanelTeam = false;
#endif
bool conveyorEnabled = true;
bool waitForSwitchRelease = false;
bool busReady = false;
bool sensorReady = false;
bool haveSample = false;
bool streamSamples = false;
bool sensorLightOn = true;
bool ballIndicatorOn = false;
uint8_t samplesUntilSettled = 0;
#ifndef BALLPOINT_GAME
uint32_t lastPotAt = 0;
#endif
uint32_t lastSensorAt = 0;
uint32_t lastBallAt = 0;
unsigned long ballCount = 0;
#ifdef BALLPOINT_GAME
int16_t potRaw = -1;
#else
uint16_t potRaw = 0;
#endif
float duty = 0.0f;
TeamCounts occupancy{};
RgbcSample latest{};

#if defined(BALLPOINT_BENCH_ESPNOW) || defined(BALLPOINT_GAME)
TileInputs tileInputs;
#endif

#ifdef BALLPOINT_BENCH_ESPNOW
TeamCounts radioOccupancy{};
bool radioReady = false;
bool radioDrive = false;

void pollRadio(uint32_t now) {
  tileInputs.poll(now);
  radioOccupancy = {};
  for (const auto& tile : tileInputs.records()) {
    const TileState state = tile.report.state;
    if (state == TileState::Red || state == TileState::Both) ++radioOccupancy.red;
    if (state == TileState::Blue || state == TileState::Both) ++radioOccupancy.blue;
  }
}
#endif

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
  ballIndicator[0] = color.nscale8(kBallIndicatorBrightness);
  FastLED.show();
}

#ifdef BALLPOINT_GAME
bool updateGameStack(uint32_t now, bool force = false) {
  const bool modePreview = roundStart.waiting() && !scoring.finished() && !colorAutotuning;
  return gameStackLight.update(activeConfig, scoring, now, force, modePreview);
}
#endif

void handleStackLight(const char* args) {
#ifdef BALLPOINT_GAME
  if (scoring.won()) {
    Serial.println("STACK VICTORY");
    return;
  }
  if (strcmp(args, " AUTO") == 0) {
    updateGameStack(millis(), true);
    FastLED.show();
    Serial.println("STACK AUTO");
    return;
  }
  if (strncmp(args, " FLASH", 6) == 0) {
    for (const auto& color : kStackLightColors) {
      if (args[6] != ' ' || strcmp(args + 7, color.name) != 0) continue;
      const uint32_t now = millis();
      gameStackLight.flashBall(CRGB(uint32_t(color.color)), now);
      if (updateGameStack(now)) FastLED.show();
      Serial.printf("STACK FLASH %s GPIO%u brightness=%u/255\n", color.name, unsigned(kStackLightPin),
                    unsigned(gameStackLight.brightness()));
      return;
    }
    Serial.println("Use STACK FLASH <RED|BLUE|YELLOW|GREEN>");
    return;
  }
#endif
  if (!parseStackLightArgs(args, stackLight)) {
    Log.warningln("Use STACK <RED|BLUE|YELLOW|GREEN> [0-255], STACK BRIGHTNESS <0-255>, or STACK OFF");
    return;
  }
  if (*args) {
    CRGB color{uint32_t(stackLight.color)};
    color.nscale8(stackLight.brightness);
    fill_solid(stackLightPixels, kStackLightPixelCount, color);
    FastLED.show();
  }
  Serial.printf("STACK %s brightness=%u/255\n", stackLightColorName(stackLight.color),
                unsigned(stackLight.brightness));
}

#ifndef BALLPOINT_GAME
void readPot() {
  uint32_t sum = 0;
  for (unsigned i = 0; i < 8; ++i) sum += analogRead(kPotPin);
  potRaw = uint16_t((sum + 4) / 8);
}
#endif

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

#ifdef BALLPOINT_GAME
const char* gameTeamName() {
  return activeConfig.team == RED ? "RED" : activeConfig.team == BLU ? "BLUE" : "NEUTRAL";
}

void stopConveyor() {
  conveyorEnabled = false;
  targetRpm = 0.0;
  duty = 0.0f;
  if (motorReady) motor.setDuty(duty);
}

uint16_t randomAmbientTrack() {
  constexpr auto first = GameSounds::kFirstAmbientTrack;
  constexpr auto count = GameSounds::kLastAmbientTrack - first + 1;
  return first + esp_random() % count;
}

void resetRoundEffects() {
  waitForSwitchRelease = true;
  detector.reset();
  ballCount = 0;
  ballIndicatorOn = false;
  ballIndicator[0] = CRGB::Black;
  gameStackLight.reset();
}

void selectRoundMode() {
  if (!colorAutotuning) {
    stopConveyor();
    ConveyorStepResult finished{};
    const auto stepEnd = conveyorStep.abort(ConveyorStepEnd::Stopped, finished);
    if (stepEnd != ConveyorStepEnd::None) printStepResult(stepEnd, finished);
    conveyorEnabled = true;
  }
  roundStart.wait();
  resetRoundEffects();
  gameSounds.intermission(randomAmbientTrack());
  Serial.printf("GAME READY team=%s. Press the local switch to start.\n", gameTeamName());
}

void startNewRound() {
  scoring = {};
  resetRoundEffects();
  conveyorEnabled = true;
  gameSounds.start();
  Serial.printf("GAME NEW team=%s score=0/%u\n", gameTeamName(), unsigned(activeConfig.scoreToWin));
}

void reportVictoryIfReached(uint32_t now, bool winningHit = false) {
  if (!conveyorEnabled || conveyorStep.running() || !scoring.updateVictory(activeConfig.scoreToWin)) return;
  stopConveyor();
  roundStart.wait();
  const auto winner = scoring.winner(activeConfig.team);
  gameStackLight.startVictory(winner, now);
  gameSounds.end(GameEnd::Victory, now, winningHit, randomAmbientTrack());
  Serial.printf("VICTORY score=%u target=%u\n", unsigned(scoring.total()), unsigned(activeConfig.scoreToWin));
}
#endif

void updateMotor(Proximity& input, uint32_t now) {
  occupancy = input.poll(now);
#ifdef BALLPOINT_GAME
  panelInputs.poll(now);
  PanelReadings readings;
  panelInputs.read(kScoreModuleId, 1, now, readings.scoreToWin);
  panelInputs.read(kSpeedTeamModuleId, 1, now, readings.speed);
  const bool teamAvailable = panelInputs.read(kSpeedTeamModuleId, 2, now, readings.team) &&
                             readings.team >= -1 && readings.team <= 1;
  potRaw = readings.speed >= 0 ? min(readings.speed, kPanelSpeedMax) : -1;
  const auto panelConfig = ControlPanel(fallbackConfig()).read(readings);
  // Adopt the switch's initial position while the panel comes online at boot.
  if (teamAvailable && !havePanelTeam && now - panelStartedAt < kPanelStartupMs) activeConfig.team = panelConfig.team;
  havePanelTeam |= teamAvailable;
  const bool modeChanged = applyPanelConfiguration(activeConfig, panelConfig, scoring);
  if (modeChanged) selectRoundMode();
  if (roundStart.update(occupancy.occupied(), !modeChanged && !colorAutotuning &&
                        !conveyorStep.running() && gameSounds.readyForRound())) {
    startNewRound();
  }
  tileInputs.poll(now);
  gameInputs = ConveyorInputs(activeConfig.team, activeConfig.localSwitchEnabled, occupancy.occupied());
  for (const auto& tile : tileInputs.records()) gameInputs.addTile(tile.report.state);
  const double playRpm = gameInputs.targetRpm(activeConfig.minRpm);
  const bool held = playRpm > 0.0;
  const bool playing = !roundStart.waiting();
  reportVictoryIfReached(now);
#else
#ifdef BALLPOINT_BENCH_ESPNOW
  pollRadio(now);
  if (radioDrive) {
    occupancy.red += radioOccupancy.red;
    occupancy.blue += radioOccupancy.blue;
  }
#endif
  const double playRpm = conveyorTargetRpm(potRaw, kPotRawMin, kPotRawMax);
  const bool held = occupancy.occupied();
  constexpr bool playing = true;
#endif
  portENTER_CRITICAL(&encoderMux);
  lastEncoderReading = {encoderFeedback.count, encoderFeedback.lastEdgeUs, encoderFeedback.periodUs};
  portEXIT_CRITICAL(&encoderMux);
  const uint64_t nowUs = esp_timer_get_time();
  measuredRpm = conveyorMeasuredRpm(lastEncoderReading, nowUs);
  if (!held) waitForSwitchRelease = false;
  const bool wasTesting = conveyorStep.running();
  const bool wasDrivingStep = conveyorStep.driving();
  const bool enabled = motorReady && conveyorEnabled;
#ifdef BALLPOINT_GAME
  const bool calibratingDrive = motorReady && colorAutotuning && colorAutotune.driving();
#else
  constexpr bool calibratingDrive = false;
#endif
  ConveyorStepResult finished{};
  ConveyorStepEnd stepEnd = enabled ? conveyorStep.update(now, finished) :
      conveyorStep.abort(ConveyorStepEnd::Stopped, finished);
  if (wasTesting && !conveyorStep.running()) waitForSwitchRelease = held;

  const bool requested = calibratingDrive || (enabled && (conveyorStep.running() ? conveyorStep.driving() :
                                                         playing && held && !waitForSwitchRelease));
  if (conveyorStep.running()) {
    targetRpm = conveyorStep.driving() ? conveyorStep.targetRpm() : 0.0;
  } else {
#ifdef BALLPOINT_GAME
    targetRpm = calibratingDrive ? kColorAutotuneRpm : requested ? playRpm : 0.0;
#else
    targetRpm = playRpm;
#endif
  }
  const ConveyorState next = conveyorRun.update(requested, nowUs, lastEncoderReading.count, measuredRpm > 0.0);
#ifdef BALLPOINT_GAME
  const double nominalDuty = conveyorDriveDutyEstimate(targetRpm, receiverSettings.hold20Permille() / 1000.0);
  const double startupDuty = conveyorStartupDuty(nominalDuty, receiverSettings.startupPermille() / 1000.0);
#else
  const double nominalDuty = conveyorDriveDutyEstimate(targetRpm);
  const double startupDuty = conveyorStartupDuty(nominalDuty);
#endif
  const uint16_t previousDuty = dutyPermille();
  duty = 0.0f;
  if (next == ConveyorState::Starting) {
    duty = float(startupDuty);
  } else if (next == ConveyorState::Tracking) {
    controlRpm = measuredRpm;
#ifdef BALLPOINT_GAME
    if (conveyorState != ConveyorState::Tracking) lowSpeedFeedback.begin(lastEncoderReading, targetRpm);
    const double lowSpeedRpm = lowSpeedFeedback.update(lastEncoderReading, nowUs);
    if (targetRpm < kConveyorPotMinRpm) controlRpm = lowSpeedRpm;
#endif
    speedPid.SetOutputLimits(-nominalDuty, 1.0 - nominalDuty);
    if (conveyorState != ConveyorState::Tracking) {
      dutyCorrection = 0.0;
      speedPid.SetMode(AUTOMATIC);
    }
    speedPid.Compute();
    const double closedLoopDuty = constrain(nominalDuty + dutyCorrection, 0.0, 1.0);
#ifdef BALLPOINT_GAME
    duty = float(conveyorTrackingDuty(targetRpm, closedLoopDuty, startupDuty, nowUs - lastEncoderReading.lastEdgeUs));
#else
    duty = float(closedLoopDuty);
#endif
  }
  motor.setDuty(duty);

  if (next != ConveyorState::Tracking && conveyorState == ConveyorState::Tracking) {
    speedPid.SetMode(MANUAL);
  }
  if (next == ConveyorState::EncoderFault && conveyorState != ConveyorState::EncoderFault) {
    const char* reason = conveyorState == ConveyorState::Starting ?
        "fewer than two usable encoder pulses at startup" : "encoder feedback lost while running";
#ifdef BALLPOINT_GAME
    const char* reset = "Release active pads and the local switch before retrying.";
#elif defined(BALLPOINT_BENCH_ESPNOW)
    const char* reset = radioDrive ? "Release the switch and any occupied pads before retrying." :
        "Release the switch before retrying.";
#else
    const char* reset = "Release the switch before retrying.";
#endif
    Log.warningln("Conveyor stopped: %s. %s", reason, reset);
    Serial.printf("ENCODER target=%.1f last_pwm=%u/1000 last_edge_age_ms=%lu last_period_us=%lu edges=%lu\n",
                  targetRpm, unsigned(previousDuty),
                  static_cast<unsigned long>((nowUs - lastEncoderReading.lastEdgeUs) / 1000),
                  static_cast<unsigned long>(lastEncoderReading.periodUs),
                  static_cast<unsigned long>(lastEncoderReading.count));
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

void resetPassage() {
  detector.reset();
#ifdef BALLPOINT_GAME
  scoring.resetBlockageTimer();
#endif
}

void setSensorLight(bool on) {
  if (on != sensorLightOn) {
    // Discard the in-progress passage and let the new lighting settle before rearming.
    resetPassage();
    samplesUntilSettled = kLightSettlingSamples;
    sensorLightOn = on;
  }
  digitalWrite(kSensorLedPin, on ? HIGH : LOW);  // Release the open drain for light on.
}

#ifdef BALLPOINT_GAME
void applyColorCalibration(const ColorCalibration& calibration) {
  detector.setThresholds(calibration.enter, calibration.exit);
  detector.setColorProfile(calibration.colors);
  scoring.resetBlockageTimer();
}

bool saveReceiverSettings(const ReceiverSettings& candidate) {
  if (!eepromReady || !candidate.valid()) return false;
  const auto record = encodeSettings(candidate);
  ReceiverSettingsRecord previous{};
  receiverEeprom.get(0, previous);
  if (memcmp(&record, &previous, sizeof(record)) != 0) {
    receiverEeprom.put(0, record);
    if (!receiverEeprom.commit()) {
      receiverEeprom.put(0, previous);
      return false;
    }
  }
  receiverSettings = candidate;
  return true;
}

void printColorProfile(const char* label, const ColorProfile& profile) {
  for (unsigned i = 0; i < 3; ++i) {
    const auto& center = profile.centers[i];
    Serial.printf("%s %s rgb=%.5f,%.5f,%.5f radius=%.5f\n", label, colorName(kCalibrationColors[i]),
                  double(center.red), double(center.green), double(center.blue), double(profile.radii[i]));
  }
}

DFRobotDFPlayerMini& audioPlayer() {
  static DFRobotDFPlayerMini player;
  static bool initialized = false;
  if (!initialized) {
    Serial1.begin(9600, SERIAL_8N1, kDfPlayerRxPin, kDfPlayerTxPin);
    player.begin(Serial1, false, false);  // Wait for query replies without resetting the player.
    player.setTimeOut(250);
    initialized = true;
  }
  return player;
}

void pollAudioEvents() {
  auto& player = audioPlayer();
  if (!player.available()) return;
  const auto type = player.readType();
  const int value = player.read();
  if (type == DFPlayerCardOnline || (type == DFPlayerFeedBack && player.readCommand() == 0x48 && value > 0)) {
    audioPlayback.cardReady();
  }
  if (type == DFPlayerCardRemoved) audioPlayback.cardUnavailable();
  if (type == DFPlayerError && audioPlayback.ready()) {
    Serial.printf("DFPLAYER playback error=%d\n", value);
    if (value == Busy) audioPlayback.cardUnavailable();
  }
  if (type == DFPlayerPlayFinished && !audioPlayback.looping()) {
    Serial.printf("DFPLAYER finished SD track %d\n", value);
  }
}

void serviceAudio(uint32_t now) {
  pollAudioEvents();
  DfPlayerCommand command;
  if (Serial1.availableForWrite() < 10 || !audioPlayback.next(now, command)) return;

  // The library's send methods delay after writing. Game cues use the same
  // no-ACK frames, paced by DfPlayerPlayback so the motor and sensor stay live.
  uint8_t frame[] = {0x7E, 0xFF, 0x06, uint8_t(command.op), 0, uint8_t(command.value >> 8),
                     uint8_t(command.value), 0, 0, 0xEF};
  uint16_t checksum = 0;
  for (uint8_t i = 1; i <= 6; ++i) checksum -= frame[i];
  frame[7] = uint8_t(checksum >> 8);
  frame[8] = uint8_t(checksum);
  Serial1.write(frame, sizeof(frame));
  if (command.op == DfPlayerOp::Play || command.op == DfPlayerOp::Loop) {
    Serial.printf("DFPLAYER sent %s for SD track %u at volume %u/30\n",
                  command.op == DfPlayerOp::Loop ? "loop" : "play", unsigned(command.value),
                  unsigned(DfPlayerPlayback::kVolume));
  } else if (command.op == DfPlayerOp::Stop) {
    Serial.println("DFPLAYER sent stop");
  }
}

void printAudioStatus() {
  if (duty > 0.0f || conveyorStep.running() || colorAutotuning) {
    Serial.println("AUDIO STATUS is available while the conveyor is stopped and tests are idle.");
    return;
  }

  auto& player = audioPlayer();
  // Discard any queued card or playback announcements before the queries.
  while (Serial1.available()) Serial1.read();
  const int state = player.readState();
  const bool stateReply = state >= 0 && player.readCommand() == 0x42;
  const int stateError = player.readType() == DFPlayerError ? player.read() : -1;
  int playingTrack = -1;
  if (stateReply && (state & 0xFF) == 1) {
    const int track = player.readCurrentFileNumber(DFPLAYER_DEVICE_SD);
    if (track > 0 && player.readCommand() == 0x4C) playingTrack = track;
  }
  const int tracks = player.readFileCounts(DFPLAYER_DEVICE_SD);
  const bool cardReply = tracks >= 0 && player.readCommand() == 0x48;
  const int cardError = player.readType() == DFPlayerError ? player.read() : -1;
  if (cardReply && tracks > 0) audioPlayback.cardReady();
  else if (cardError == Busy) audioPlayback.cardUnavailable();
  audioPlayback.deferAfterDiagnostics(millis());
  const bool replied = stateReply || cardReply || stateError >= 0 || cardError >= 0;
  Serial.printf("DFPLAYER %s UART1 RX=GPIO%u TX=GPIO%u baud=9600\n",
                replied ? "ONLINE" : "NO REPLY", unsigned(kDfPlayerRxPin), unsigned(kDfPlayerTxPin));
  if (stateReply) Serial.printf("DFPLAYER state=0x%04X\n", unsigned(state));
  if (playingTrack > 0) Serial.printf("DFPLAYER playing SD track %d\n", playingTrack);
  if (stateError >= 0) Serial.printf("DFPLAYER state query error=%d\n", stateError);
  if (cardReply) {
    Serial.printf("DFPLAYER sd_tracks=%d\n", tracks);
  } else if (cardError >= 0) {
    Serial.printf("DFPLAYER SD query error=%d\n", cardError);
  } else if (replied) {
    Serial.println("DFPLAYER SD track count unavailable");
  }
}

void playAudioTrack(const char* args, bool repeat) {
  const char* command = repeat ? "AUDIO LOOP" : "AUDIO PLAY";
  char* end;
  const long track = strtol(args, &end, 10);
  while (*end == ' ') ++end;
  if (track < 1 || track > 2999 || *end != '\0') {
    Serial.printf("Use %s <trackid> with an SD track index from 1 to 2999.\n", command);
    return;
  }
  if (duty > 0.0f || conveyorStep.running() || colorAutotuning) {
    Serial.printf("%s is available while the conveyor is stopped and tests are idle.\n", command);
    return;
  }

  audioPlayback.play(uint16_t(track), repeat);
  if (!audioPlayback.ready()) Serial.println("DFPLAYER waiting for the SD card");
}

void printReceiverSettings() {
  Serial.printf("SETTINGS clear_enter=%u clear_exit=%u color_profile=%s gain=%s lamp=%s stack=%u/255\n",
                unsigned(detector.enterThreshold()), unsigned(detector.exitThreshold()),
                receiverSettings.calibration.colors.valid() ? "CALIBRATED" : "FACTORY",
                sensorGain == BallSensor::Gain::X16 ? "16X" : "4X", sensorLightOn ? "ON" : "OFF",
                unsigned(stackLight.brightness));
  Serial.printf("SETTINGS Kp=%.5g Ki=%.5g Kd=%.5g fallback_team=%d fallback_min=%.1f fallback_win=%u local_switch=%u\n",
                speedPid.GetKp(), speedPid.GetKi(), speedPid.GetKd(), int(receiverSettings.fallbackTeam),
                double(receiverSettings.fallbackMinRpm), unsigned(receiverSettings.fallbackWin),
                unsigned(receiverSettings.localSwitch));
  Serial.printf("SETTINGS DRIVE startup=%u/1000 hold_20rpm=%u/1000\n",
                unsigned(receiverSettings.startupPermille()), unsigned(receiverSettings.hold20Permille()));
  const auto& profile = receiverSettings.calibration.colors;
  if (profile.valid()) printColorProfile("COLOR PROFILE", profile);
}

void loadReceiverSettings() {
  eepromReady = receiverEeprom.begin(sizeof(ReceiverSettingsRecord));
  ReceiverSettingsRecord record{};
  if (eepromReady) receiverEeprom.get(0, record);
  const bool loaded = eepromReady && decodeSettings(record, receiverSettings);
  Serial.printf("SETTINGS %s\n", loaded ? "loaded from EEPROM" : eepromReady ? "using defaults" : "EEPROM unavailable");
  applyColorCalibration(receiverSettings.calibration);
  speedPid.SetTunings(receiverSettings.kp, receiverSettings.ki, receiverSettings.kd);
  stackLight.brightness = receiverSettings.stackBrightness;
  gameStackLight.setBrightness(receiverSettings.stackBrightness);
  sensorGain = receiverSettings.sensorHighGain ? BallSensor::Gain::X16 : BallSensor::Gain::X4;
  setSensorLight(receiverSettings.lampOn != 0);
  activeConfig = fallbackConfig();
}

void promptColorBall() {
  Serial.printf("COLOR AUTOTUNE feed %s, %u/%u accepted in this batch, speed=%.1f RPM\n",
                colorName(colorAutotune.expectedColor()), colorAutotune.count() % ColorAutotune::kBallsPerColor,
                ColorAutotune::kBallsPerColor, measuredRpm);
}

void endColorAutotune(const char* message, bool restoreLamp) {
  colorAutotuning = false;
  stopConveyor();
  if (restoreLamp) {
    setSensorLight(lampBeforeAutotune);
    if (sensorGain != gainBeforeAutotune) {
      sensorGain = gainBeforeAutotune;
      sensorReady = sensor.begin(sensorGain);
      haveSample = false;
      samplesUntilSettled = kLightSettlingSamples;
    }
  }
  resetPassage();
  waitForSwitchRelease = true;
  Serial.printf("COLOR AUTOTUNE %s. Conveyor stays paused, enter RUN to resume.\n", message);
}

void printCalibrationPass(const char* result, BallColor label) {
  const auto& sample = colorAutotune.lastSample();
  Serial.printf("COLOR AUTOTUNE %s %u/%u %s R=%u G=%u B=%u C=%u peak_clear=%u rise=%d frames=%u span_ms=%lu",
                result, colorAutotune.count(), ColorAutotune::kTotalBalls, colorName(label),
                unsigned(sample.red), unsigned(sample.green), unsigned(sample.blue), unsigned(sample.clear),
                unsigned(colorAutotune.lastPeak()), int(sample.clear) - int(colorAutotune.emptyMax()),
                colorAutotune.lastFrames(), static_cast<unsigned long>(colorAutotune.lastPassMs()));
  ColorPoint reflected{};
  if (std::max({sample.red, sample.green, sample.blue, sample.clear}) < BallSensor::kSaturationCount &&
      reflectedColor(sample, colorAutotune.background(), reflected)) {
    const auto& prior = receiverSettings.calibration.colors;
    Serial.printf(" reflected_rgb=%.3f,%.3f,%.3f prior=%s",
                  double(reflected.red), double(reflected.green), double(reflected.blue),
                  prior.valid() ? colorName(prior.classify(reflected)) : "NONE");
  }
}

void printAutotuneFit(const char* result, BallSensor::Gain gain) {
  const auto& fit = colorAutotune.calibration();
  Serial.printf("COLOR AUTOTUNE %s gain=%s lamp=ON clear_enter=%u clear_exit=%u\n",
                result, gain == BallSensor::Gain::X16 ? "16X" : "4X", unsigned(fit.enter), unsigned(fit.exit));
  printColorProfile("COLOR AUTOTUNE fit", fit.colors);
  const auto& profile = fit.colors;
  Serial.printf("COLOR AUTOTUNE fit gaps red_green=%.4f red_blue=%.4f green_blue=%.4f\n",
                double(colorDistance(profile.centers[0], profile.centers[1]) - profile.radii[0] - profile.radii[1]),
                double(colorDistance(profile.centers[0], profile.centers[2]) - profile.radii[0] - profile.radii[2]),
                double(colorDistance(profile.centers[1], profile.centers[2]) - profile.radii[1] - profile.radii[2]));
}

void processColorAutotune(const RgbcSample& sample, uint32_t now) {
  colorLastSampleAt = now;
  auto event = colorAutotune.update(sample, now);
  if (event == ColorAutotune::Event::None) {
    const bool speedReady = conveyorState == ConveyorState::Tracking &&
        measuredRpm >= 0.8 * kColorAutotuneRpm && measuredRpm <= 1.2 * kColorAutotuneRpm;
    event = colorAutotune.advance(now, speedReady, sample);
  }
  switch (event) {
    case ColorAutotune::Event::None:
      return;
    case ColorAutotune::Event::BaselineReady: {
      const auto& rgb = colorAutotune.background();
      Serial.printf("COLOR AUTOTUNE baseline mean_R=%.1f mean_G=%.1f mean_B=%.1f clear=%u..%u "
                    "empty_limit=%u capture_gate=%u confirm_gate=%u samples=%u\n",
                    double(rgb.red), double(rgb.green), double(rgb.blue), unsigned(colorAutotune.emptyMin()),
                    unsigned(colorAutotune.emptyMax()), unsigned(colorAutotune.emptyMax()) + 1u,
                    unsigned(colorAutotune.gate()), unsigned(colorAutotune.confirmGate()), ColorAutotune::kBaselineSamples);
      Serial.printf("COLOR AUTOTUNE starting conveyor at %.0f RPM. Wait for the feed prompt.\n", kColorAutotuneRpm);
      return;
    }
    case ColorAutotune::Event::FeedReady:
      promptColorBall();
      return;
    case ColorAutotune::Event::IgnoreSmall:
      printCalibrationPass("ignored transient", colorAutotune.expectedColor());
      Serial.printf(" reason=usable Clear below %u\n", unsigned(colorAutotune.confirmGate()));
      return;
    case ColorAutotune::Event::RetryClipped:
    case ColorAutotune::Event::RetryWeak:
      printCalibrationPass("unusable pass", colorAutotune.expectedColor());
      Serial.println(event == ColorAutotune::Event::RetryClipped ?
          " reason=all captured frames clipped; feed one more" :
          " reason=no unclipped RGB channel rose above empty; feed one more");
      return;
    case ColorAutotune::Event::Accepted:
    case ColorAutotune::Event::BatchDone:
    case ColorAutotune::Event::Complete:
      break;
    case ColorAutotune::Event::Failed:
      if (colorAutotune.count() == ColorAutotune::kTotalBalls) {
        stopConveyor();
        printCalibrationPass("accepted", ColorAutotune::batchColor(2));
        Serial.println();
        printAutotuneFit("rejected fit", sensorGain);
      }
      endColorAutotune(colorAutotune.failure(), true);
      return;
  }
  const unsigned count = colorAutotune.count();
  const BallColor label = ColorAutotune::batchColor((count - 1) / ColorAutotune::kBallsPerColor);
  if (event != ColorAutotune::Event::Accepted) stopConveyor();
  printCalibrationPass("accepted", label);
  Serial.println();
  if (event == ColorAutotune::Event::Accepted) return;
  if (event == ColorAutotune::Event::BatchDone) {
    Serial.printf("COLOR AUTOTUNE %s batch complete (%u/%u total). Conveyor paused for %lu seconds.\n",
                  colorName(label), count, ColorAutotune::kTotalBalls,
                  static_cast<unsigned long>(ColorAutotune::kBatchPauseMs / 1000));
    return;
  }
  ReceiverSettings candidate = receiverSettings;
  candidate.calibration = colorAutotune.calibration();
  candidate.lampOn = 1;
  candidate.sensorHighGain = sensorGain == BallSensor::Gain::X16;
  printAutotuneFit("writing EEPROM", sensorGain);
  if (!saveReceiverSettings(candidate)) {
    endColorAutotune("EEPROM save failed; previous calibration kept", true);
    return;
  }
  applyColorCalibration(candidate.calibration);
  endColorAutotune("complete, calibration saved to EEPROM", false);
}

void startColorAutotune(BallSensor::Gain gain) {
  if (colorAutotuning) {
    if (colorAutotune.ready()) {
      Serial.printf("COLOR AUTOTUNE accepted=%u clear_now=%u capture_gate=%u confirm_gate=%u\n", colorAutotune.count(),
                    unsigned(latest.clear), unsigned(colorAutotune.gate()), unsigned(colorAutotune.confirmGate()));
      if (colorAutotune.feeding()) promptColorBall();
      else Serial.println("COLOR AUTOTUNE wait for the next feed prompt");
    } else {
      Serial.println("COLOR AUTOTUNE measuring empty chute");
    }
    return;
  }
  if (!sensorReady || !eepromReady || !motorReady) {
    Serial.println("COLOR AUTOTUNE requires the color sensor, EEPROM and conveyor");
    return;
  }
  conveyorEnabled = false;
  updateMotor(proximity, millis());
  resetPassage();
  lampBeforeAutotune = sensorLightOn;
  gainBeforeAutotune = sensorGain;
  setSensorLight(true);
  if (sensorGain != gain) {
    sensorGain = gain;
    sensorReady = sensor.begin(sensorGain);
    haveSample = false;
    samplesUntilSettled = kLightSettlingSamples;
    if (!sensorReady) {
      endColorAutotune("could not change sensor gain; previous calibration kept", true);
      return;
    }
  }
  colorAutotune = ColorAutotune(gain);
  colorLastSampleAt = millis();
  colorAutotuning = true;
  Serial.printf("COLOR AUTOTUNE measuring empty chute at %s gain. Leave it clear until prompted.\n",
                sensorGain == BallSensor::Gain::X16 ? "16X" : "4X");
}
#endif

void updateSensor(uint32_t now) {
  if (!busReady) return;
  const uint32_t interval = sensorReady ? BallSensor::kSampleIntervalMs : kSensorRetryMs;
  if (now - lastSensorAt < interval) return;
  lastSensorAt = now;

  if (!sensorReady) {
    sensorReady = sensor.begin(sensorGain);
    if (sensorReady) Log.infoln("TCS34725 ready at I2C address 0x29");
    return;
  }

  const auto reading = sensor.read(latest);
  if (reading == BallSensor::Reading::BusError) {
    sensorReady = haveSample = false;
    resetPassage();
#ifdef BALLPOINT_GAME
    if (colorAutotuning) endColorAutotune("sensor connection lost; previous calibration kept", true);
#endif
    Log.warningln("TCS34725 read failed, retrying");
    return;
  }
  if (reading == BallSensor::Reading::NotReady) return;

  haveSample = true;
  if (streamSamples) {
    Serial.printf("%lu,%d,%u,%u,%u,%u,%u\n", static_cast<unsigned long>(now), int(potRaw),
                  unsigned(dutyPermille()), unsigned(latest.red), unsigned(latest.green),
                  unsigned(latest.blue), unsigned(latest.clear));
  }
  if (samplesUntilSettled != 0) {
    --samplesUntilSettled;
    return;
  }
#ifdef BALLPOINT_GAME
  if (colorAutotuning) {
    processColorAutotune(latest, now);
    return;
  }
  if (roundStart.waiting()) return;
#endif
  BallPassage passage{};
  const bool passed = detector.update(latest, passage);
#ifdef BALLPOINT_GAME
  if (scoring.updateBlockage(targetRpm > 0.0 && detector.occupied(), now)) {
    stopConveyor();
    roundStart.wait();
    gameSounds.end(GameEnd::ChuteBlocked, now, false, randomAmbientTrack());
    ballIndicatorOn = false;
    showBallIndicator(CRGB::Orange);
    Serial.printf("GAMEOVER reason=CHUTE_BLOCKED blocked_ms=%lu score=%u\n",
                  static_cast<unsigned long>(kChuteBlockageMs), unsigned(scoring.total()));
    return;
  }
#endif
  if (passed) {
    lastBallAt = now;
    ballIndicatorOn = true;
#ifdef BALLPOINT_GAME
    const bool blueFallback = passage.color == BallColor::Unknown;
    const CRGB color = indicatorColor(blueFallback ? BallColor::Blue : passage.color);
    const uint32_t flashAt = millis();
    ballIndicator[0] = color;
    ballIndicator[0].nscale8(kBallIndicatorBrightness);
    gameStackLight.flashBall(color, flashAt);
    gameStackLight.update(activeConfig, scoring, flashAt);
    FastLED.show();
#else
    constexpr bool blueFallback = false;
    showBallIndicator(indicatorColor(passage.color));
#endif
    const auto& sample = passage.sample;
    Log.infoln("BALL %u %u ms %s R=%d G=%d B=%d C=%d%s", ++ballCount, static_cast<unsigned long>(now),
               colorName(passage.color), int(sample.red), int(sample.green), int(sample.blue), int(sample.clear),
               blueFallback ? " score_color=BLUE" : "");
#ifdef BALLPOINT_GAME
    if (blueFallback) {
      const auto& background = detector.background();
      ColorPoint reflected{};
      if (reflectedColor(sample, background, reflected)) {
        Serial.printf("COLOR UNKNOWN empty_rgb=%.1f,%.1f,%.1f reflected_rgb=%.3f,%.3f,%.3f\n",
                      double(background.red), double(background.green), double(background.blue),
                      double(reflected.red), double(reflected.green), double(reflected.blue));
      }
    }
    const TeamColor scoreColor = scoringColor(passage.color);
    if (conveyorEnabled && !conveyorStep.running() && scoring.recordBall(activeConfig.team, scoreColor)) {
      Serial.printf("SCORE %u/%u\n", unsigned(scoring.total()), unsigned(activeConfig.scoreToWin));
      gameSounds.scored(scoreColor);
      reportVictoryIfReached(now, true);
    }
#endif
  }
}

#ifdef BALLPOINT_GAME
struct TileCounts {
  unsigned online = 0;
  unsigned red = 0;
  unsigned blue = 0;
};

TileCounts tileCounts() {
  TileCounts counts;
  for (const auto& tile : tileInputs.records()) {
    const TileState state = tile.report.state;
    if (state != TileState::Unavailable) ++counts.online;
    if (state == TileState::Red || state == TileState::Both) ++counts.red;
    if (state == TileState::Blue || state == TileState::Both) ++counts.blue;
  }
  return counts;
}

const char* gameStateName() {
  if (scoring.finished()) return "GAMEOVER";
  if (roundStart.waiting()) return "READY";
  return conveyorEnabled ? "RUNNING" : "STOPPED";
}
#endif

void printQuickStatus() {
  Serial.printf("%s target=%.1f measured=%.1f rpm pot=%d pwm=%u/1000 edges=%lu balls=%lu",
                conveyorStateName(conveyorState), targetRpm, measuredRpm, int(potRaw),
                unsigned(dutyPermille()), static_cast<unsigned long>(lastEncoderReading.count), ballCount);
#ifdef BALLPOINT_GAME
  const TileCounts counts = tileCounts();
  const uint32_t now = millis();
  Serial.printf(" game=%s team=%s score=%u/%u min=%.1f max=%.1f active=%u/%u tiles=%u red=%u blue=%u panel1=%s panel2=%s",
                gameStateName(), gameTeamName(), unsigned(scoring.total()), unsigned(activeConfig.scoreToWin),
                activeConfig.minRpm, kConveyorMaxRpm, unsigned(gameInputs.active()), unsigned(gameInputs.available()),
                counts.online, counts.red, counts.blue,
                panelInputs.online(kScoreModuleId, now) ? "ON" : "OFF",
                panelInputs.online(kSpeedTeamModuleId, now) ? "ON" : "OFF");
  if (scoring.endReason() == GameEnd::ChuteBlocked) Serial.print(" reason=CHUTE_BLOCKED");
#else
  Serial.printf(" red=%lu blue=%lu", static_cast<unsigned long>(occupancy.red),
                static_cast<unsigned long>(occupancy.blue));
#ifdef BALLPOINT_BENCH_ESPNOW
  Serial.printf(" radio=%s radio_red=%lu radio_blue=%lu", radioDrive ? "ON" : "OFF",
                static_cast<unsigned long>(radioOccupancy.red), static_cast<unsigned long>(radioOccupancy.blue));
#endif
#endif
  Serial.println();
}

void printStatus() {
#ifdef BALLPOINT_GAME
  Log.infoln("Motor %s, panel pot %d, PWM %d/1000", duty > 0.0f ? "RUNNING" : "OFF", int(potRaw), int(dutyPermille()));
#else
  Log.infoln("Motor %s, pot ADC %d, PWM %d/1000", duty > 0.0f ? "RUNNING" : "OFF", int(potRaw), int(dutyPermille()));
#endif
  Serial.printf("Speed %s, target %.1f RPM, measured %.1f RPM, encoder edges %lu\n",
                conveyorStateName(conveyorState), targetRpm, measuredRpm,
                static_cast<unsigned long>(lastEncoderReading.count));
  Serial.printf("PID Kp=%.5g Ki=%.5g Kd=%.5g\n", speedPid.GetKp(), speedPid.GetKi(), speedPid.GetKd());
#ifdef BALLPOINT_GAME
  Serial.printf("Game %s team=%s score=%u/%u active=%u available=%u min=%.1f max=%.1f RPM local switch=%s\n",
                gameStateName(), gameTeamName(), unsigned(scoring.total()), unsigned(activeConfig.scoreToWin),
                unsigned(gameInputs.active()), unsigned(gameInputs.available()), activeConfig.minRpm, kConveyorMaxRpm,
                activeConfig.localSwitchEnabled ? "ON" : "OFF");
  if (scoring.endReason() == GameEnd::ChuteBlocked) Serial.println("Game over reason CHUTE_BLOCKED");
  const TileCounts counts = tileCounts();
  Serial.printf("Tiles online=%u red=%u blue=%u\n", counts.online, counts.red, counts.blue);
#else
  Log.infoln("Proximity red=%u blue=%u, conveyor control %s", static_cast<unsigned long>(occupancy.red),
             static_cast<unsigned long>(occupancy.blue), conveyorEnabled ? "ENABLED" : "DISABLED");
#endif
#ifdef BALLPOINT_BENCH_ESPNOW
  Serial.printf("ESP-NOW occupancy red=%lu blue=%lu, radio drive %s\n",
                static_cast<unsigned long>(radioOccupancy.red),
                static_cast<unsigned long>(radioOccupancy.blue), radioDrive ? "ON" : "OFF");
#endif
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
#ifdef BALLPOINT_GAME
      scoring.resetBlockageTimer();
#endif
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
#ifdef BALLPOINT_GAME
  for (const uint8_t address : {0x30, 0x31}) {
    Wire.beginTransmission(address);
    const uint8_t result = Wire.endTransmission();
    Serial.printf("I2C 0x%02X panel %s (Wire result %u)\n",
                  unsigned(address), result == 0 ? "ACK" : "no ACK", unsigned(result));
  }
#endif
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

enum class SpeedTest { Single, Autotune, Sweep };

void startSpeedTest(SpeedTest test, const char* args = nullptr) {
#ifdef BALLPOINT_GAME
  if (scoring.finished()) {
    Log.infoln("Game over. Press the local switch when ready to start a new round.");
    return;
  }
#endif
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
  const char* trace;
  if (test == SpeedTest::Autotune) {
    started = conveyorStep.startTune(now);
    trace = "AUTOTUNE";
  } else if (test == SpeedTest::Sweep) {
    started = conveyorStep.startSweep(now);
    trace = "SPEEDTEST";
  } else {
    double rpm;
    long durationMs;
    char extra;
    started = sscanf(args, "%lf %ld %c", &rpm, &durationMs, &extra) == 2 &&
        durationMs >= 0 && conveyorStep.start(rpm, uint32_t(durationMs), now);
    trace = "SINGLE";
  }
  if (!started) {
    Log.warningln("Use STEP <rpm> <ms> with 6.7 to 175 RPM and 1000 to 20000 ms");
    return;
  }
  Serial.printf("STEP TRACE %s Kp=%.5g Ki=%.5g Kd=%.5g\n", trace,
                speedPid.GetKp(), speedPid.GetKi(), speedPid.GetKd());
  Serial.println("STEP COLUMNS,ms,target_rpm,measured_rpm,pwm_permille,state");
}

void handleCommand(const char* line) {
#ifdef BALLPOINT_GAME
  if (strcmp(line, "AUDIO STATUS") == 0) {
    printAudioStatus();
    return;
  }
  if (strcmp(line, "AUDIO PLAY") == 0 || strncmp(line, "AUDIO PLAY ", 11) == 0) {
    playAudioTrack(line + 10, false);
    return;
  }
  if (strcmp(line, "AUDIO LOOP") == 0 || strncmp(line, "AUDIO LOOP ", 11) == 0) {
    playAudioTrack(line + 10, true);
    return;
  }
  if (strcmp(line, "AUDIO STOP") == 0) {
    audioPlayback.stop();
    return;
  }
  if (strcmp(line, "COLOR AUTOTUNE") == 0) {
    startColorAutotune(sensorGain);
    return;
  }
  if (strcmp(line, "COLOR AUTOTUNE 16X") == 0 || strcmp(line, "COLOR AUTOTUNE 4X") == 0) {
    startColorAutotune(strcmp(line, "COLOR AUTOTUNE 16X") == 0 ? BallSensor::Gain::X16 : BallSensor::Gain::X4);
    return;
  }
  if (strcmp(line, "COLOR AUTOTUNE CANCEL") == 0) {
    if (colorAutotuning) endColorAutotune("cancelled; previous calibration kept", true);
    else Serial.println("COLOR AUTOTUNE is idle");
    return;
  }
  if (strcmp(line, "SETTINGS SHOW") == 0) {
    printReceiverSettings();
    return;
  }
  if (colorAutotuning && (strcmp(line, "RUN") == 0 || strcmp(line, "AUTOTUNE") == 0 ||
      strcmp(line, "SPEEDTEST") == 0 ||
      strncmp(line, "STEP ", 5) == 0 || strncmp(line, "LIGHT ", 6) == 0 ||
      strncmp(line, "DRIVE ", 6) == 0 || strncmp(line, "THRESHOLDS ", 11) == 0 || strncmp(line, "SETTINGS ", 9) == 0)) {
    Serial.println("COLOR AUTOTUNE in progress. Finish or enter COLOR AUTOTUNE CANCEL.");
    return;
  }
  if (strcmp(line, "SETTINGS SAVE") == 0) {
    if (duty > 0.0f || conveyorStep.running()) {
      Serial.println("Stop the conveyor before saving settings.");
      return;
    }
    ReceiverSettings candidate = receiverSettings;
    candidate.calibration.enter = detector.enterThreshold();
    candidate.calibration.exit = detector.exitThreshold();
    candidate.kp = float(speedPid.GetKp());
    candidate.ki = float(speedPid.GetKi());
    candidate.kd = float(speedPid.GetKd());
    candidate.stackBrightness = stackLight.brightness;
    candidate.lampOn = sensorLightOn;
    if (saveReceiverSettings(candidate)) {
      gameStackLight.setBrightness(candidate.stackBrightness);
      Serial.println("SETTINGS saved to EEPROM");
    } else {
      Serial.println("SETTINGS EEPROM save failed");
    }
    return;
  }
  if (strncmp(line, "DRIVE ", 6) == 0) {
    if (duty > 0.0f || conveyorStep.running()) {
      Serial.println("Stop the conveyor before adjusting drive duty.");
      return;
    }
    int startup, hold20;
    char extra;
    if (sscanf(line + 6, "%d %d %c", &startup, &hold20, &extra) != 2 ||
        !receiverSettings.setConveyorDrive(startup, hold20)) {
      Serial.println("Use DRIVE <startup PWM 750-1000> <20 RPM feedforward PWM 600-850>");
      return;
    }
    Serial.printf("DRIVE startup=%d/1000 hold_20rpm=%d/1000. Enter SETTINGS SAVE to keep it.\n", startup, hold20);
    return;
  }
  if (strncmp(line, "SETTINGS FALLBACK ", 18) == 0) {
    int team, win, local;
    float rpm;
    char extra;
    if (sscanf(line + 18, "%d %f %d %d %c", &team, &rpm, &win, &local, &extra) != 4 ||
        team < -1 || team > 1 || !(rpm >= kGameSpeedFloorLowRpm && rpm <= kGameSpeedFloorHighRpm) ||
        win < 1 || win > 99 || local < 0 || local > 1) {
      Serial.println("Use SETTINGS FALLBACK <team -1/0/1> <min RPM 30-120> <win 1-99> <local 0/1>");
      return;
    }
    receiverSettings.fallbackTeam = int8_t(team);
    receiverSettings.fallbackMinRpm = rpm;
    receiverSettings.fallbackWin = uint8_t(win);
    receiverSettings.localSwitch = uint8_t(local);
    Serial.println("SETTINGS fallback updated. Enter SETTINGS SAVE to keep it.");
    return;
  }
#endif
  if (strcmp(line, "RUN") == 0) {
#ifdef BALLPOINT_GAME
    if (roundStart.waiting()) {
      Log.infoln("Press the local switch to start the round.");
      return;
    }
#endif
    if (!motorReady) {
      Log.errorln("PWM initialization failed");
      return;
    }
    conveyorEnabled = true;
    updateMotor(proximity, millis());
    printStatus();
  } else if (strcmp(line, "STOP") == 0) {
    conveyorEnabled = false;
#ifdef BALLPOINT_GAME
    if (colorAutotuning) endColorAutotune("cancelled; previous calibration kept", true);
#endif
#ifdef BALLPOINT_BENCH_ESPNOW
    radioDrive = false;
#endif
    updateMotor(proximity, millis());
#ifdef BALLPOINT_GAME
    scoring.resetBlockageTimer();
    Log.infoln(roundStart.waiting() ? "Press the local switch to start the round."
                                    : "Game paused. Enter RUN to resume.");
  } else if (strcmp(line, "PACKETS ON") == 0 || strcmp(line, "PACKETS OFF") == 0) {
    const bool enabled = strcmp(line, "PACKETS ON") == 0;
    tileInputs.setEspNowTrace(enabled);
    Log.infoln("ESP-NOW packet trace %s", enabled ? "ON" : "OFF");
#else
    Log.infoln("Motor OFF. Type RUN to re-enable proximity control.");
#endif
#ifdef BALLPOINT_BENCH_ESPNOW
  } else if (strcmp(line, "RADIO ON") == 0 || strcmp(line, "RADIO OFF") == 0) {
    if (strcmp(line, "RADIO OFF") == 0) {
      radioDrive = false;
    } else if (radioReady && motorReady && conveyorEnabled) {
      radioDrive = true;
    } else {
      Log.warningln("RADIO ON requires a working receiver and enabled conveyor. Check startup and RUN.");
    }
    updateMotor(proximity, millis());
    printStatus();
#endif
  } else if (strcmp(line, "STATUS") == 0) {
    printStatus();
  } else if (strcmp(line, "AUTOTUNE") == 0) {
    startSpeedTest(SpeedTest::Autotune);
  } else if (strcmp(line, "SPEEDTEST") == 0) {
    startSpeedTest(SpeedTest::Sweep);
  } else if (strncmp(line, "STEP ", 5) == 0) {
    startSpeedTest(SpeedTest::Single, line + 5);
  } else if (strcmp(line, "I2C") == 0) {
    diagnoseI2c();
  } else if (strcmp(line, "RAW ON") == 0) {
#ifdef BALLPOINT_GAME
    Serial.println("ms,panel_pot,pwm_permille,red,green,blue,clear");
#else
    Serial.println("ms,pot_adc,pwm_permille,red,green,blue,clear");
#endif
    streamSamples = true;
  } else if (strcmp(line, "RAW OFF") == 0) {
    streamSamples = false;
    Log.infoln("Raw sample streaming OFF");
  } else if (strcmp(line, "LIGHT ON") == 0 || strcmp(line, "LIGHT OFF") == 0) {
    setSensorLight(strcmp(line, "LIGHT ON") == 0);
    Log.infoln("Sensor light %s", sensorLightOn ? "ON" : "OFF");
  } else if (strcmp(line, "STACK") == 0 || strncmp(line, "STACK ", 6) == 0) {
    handleStackLight(line + 5);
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
    Log.infoln("Q shows one row. QQ toggles one row per second. No Enter needed.");
    Log.infoln("Commands: RUN, STOP, STATUS, STEP <rpm> <ms>, SPEEDTEST, AUTOTUNE, PID <kp> <ki> <kd>, I2C, RAW ON, RAW OFF, LIGHT ON, LIGHT OFF, THRESHOLDS <enter> <exit>");
    Log.infoln("Stack lights: STACK, STACK <RED|BLUE|YELLOW|GREEN> [0-255], STACK BRIGHTNESS <0-255>, STACK OFF");
#ifdef BALLPOINT_GAME
    Log.infoln("STACK FLASH <RED|BLUE|YELLOW|GREEN> tests the ball flash. STACK AUTO restores the score meter.");
    Serial.println("AUDIO STATUS checks DFPlayer communication and the SD track count.");
    Serial.println("AUDIO PLAY <trackid>, AUDIO LOOP <trackid>, AUDIO STOP");
    Serial.println("COLOR AUTOTUNE [4X|16X], COLOR AUTOTUNE CANCEL, SETTINGS SHOW, SETTINGS SAVE");
    Serial.println("DRIVE <startup PWM 750-1000> <20 RPM feedforward PWM 600-850>");
    Serial.println("SETTINGS FALLBACK <team -1/0/1> <min RPM 30-120> <win target> <local 0/1>");
    Log.infoln("Team mode selects the next round. Press the local switch to start. PACKETS ON or OFF toggles tracing.");
#elif defined(BALLPOINT_BENCH_ESPNOW)
    Log.infoln("RADIO ON enables tile drive. RADIO OFF returns to switch control.");
#endif
  }
}

void pollQuickStatus(uint32_t now) {
  const bool echoedShortcut = !streamSamples && quickStatus.pending();
  if (!quickStatus.poll(now)) return;
  if (echoedShortcut) Serial.println();
  printQuickStatus();
}

void pollTerminal() {
  static char line[64];
  static size_t size = 0;
  static bool discard = false;
  for (unsigned i = 0; i < 32 && Serial.available(); ++i) {
    const int next = Serial.read();
    const uint32_t now = millis();
    // Keep the raw CSV stream free of partial command text.
    const bool echo = !streamSamples;
    if (!discard && size == 0 && (next == 'q' || next == 'Q')) {
      if (quickStatus.pending()) pollQuickStatus(now);
      if (echo) Serial.write(uint8_t(next));
      const bool print = quickStatus.press(now);
      if (echo && !quickStatus.pending()) Serial.println();
      if (print) printQuickStatus();
      continue;
    }
    if (quickStatus.finish(now)) {
      if (echo) Serial.println();
      printQuickStatus();
    }
    if (next == '\r' || next == '\n') {
      if (echo && (discard || size)) Serial.println();
      if (discard) {
        Log.warningln("Invalid command line");
      } else if (size) {
        line[size] = '\0';
        handleCommand(line);
      }
      size = 0;
      discard = false;
    } else if (next == '\b' || next == 0x7f) {
      if (!discard && size != 0) {
        --size;
        if (echo) Serial.print("\b \b");
      }
    } else if (next < ' ' || next > '~' || size == sizeof(line) - 1) {
      discard = true;
    } else if (!discard) {
      if (echo) Serial.write(uint8_t(next));
      line[size++] = next >= 'a' && next <= 'z' ? char(next - 'a' + 'A') : char(next);
    }
  }
}

}  // namespace

void setup() {
  motorReady = motor.begin();
  speedPid.SetSampleTime(kSpeedPidIntervalMs);
  pinMode(kEncoderPin, INPUT);
  encoderPulseFilter.begin(digitalRead(kEncoderPin) == HIGH, esp_timer_get_time());
  attachInterrupt(digitalPinToInterrupt(kEncoderPin), onEncoderTransition, CHANGE);
  pinMode(kRedSwitchPin, INPUT_PULLUP);
  pinMode(kSensorLedPin, OUTPUT_OPEN_DRAIN | PULLUP);
  Serial.begin(115200);
  Log.begin(LOG_LEVEL_INFO, &Serial, true);
#ifdef BALLPOINT_GAME
  const auto resetReason = esp_reset_reason();
  Serial.printf("RESET reason=%d%s\n", int(resetReason), resetReason == ESP_RST_BROWNOUT ? " BROWNOUT" : "");
  audioPlayback.begin(millis());
  audioPlayer();
  loadReceiverSettings();
#else
  detector.setThresholds(kBallClearEnter, kBallClearExit);
  setSensorLight(true);
#endif
  FastLED.addLeds<NEOPIXEL, kBallIndicatorPin>(ballIndicator, 1);
  FastLED.addLeds<NEOPIXEL, kStackLightPin>(stackLightPixels, kStackLightPixelCount);
  showBallIndicator(CRGB::Black);
#ifdef BALLPOINT_GAME
  Log.infoln("Ballpoint ready. Press the local switch to start. Press Q for status.");
  gameSounds.intermission(randomAmbientTrack());
  tileInputs.setEspNowTrace(true);
  if (!tileInputs.begin(true)) Log.errorln("ESP-NOW tile receiver failed to start");
#else
  Log.infoln("Ballpoint conveyor bench. Hold the switch to run. Press Q for status.");
#ifdef BALLPOINT_BENCH_ESPNOW
  radioReady = tileInputs.begin(false);
  if (radioReady) Log.infoln("ESP-NOW monitoring active. Use RADIO ON to let tiles drive the conveyor.");
  else Log.errorln("ESP-NOW tile receiver failed to start");
#endif
#endif
  if (!motorReady) Log.errorln("PWM initialization failed");

#ifdef BALLPOINT_GAME
  panelStartedAt = millis();
  busReady = panelInputs.begin(kSdaPin, kSclPin);
#else
  pinMode(kPotPin, INPUT);
  analogReadResolution(12);
  analogSetPinAttenuation(kPotPin, ADC_11db);
  readPot();

  busReady = Wire.begin(kSdaPin, kSclPin, 100000);
  if (busReady) Wire.setTimeOut(5);
#endif
  if (busReady) sensorReady = sensor.begin(sensorGain);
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
#ifndef BALLPOINT_GAME
  if (now - lastPotAt >= kPotIntervalMs) {
    lastPotAt = now;
    readPot();
  }
#endif
  updateMotor(proximity, now);
#ifdef BALLPOINT_GAME
  if (colorAutotuning && conveyorState == ConveyorState::EncoderFault) {
    endColorAutotune("encoder fault; previous calibration kept", true);
  } else if (colorAutotuning && now - colorLastSampleAt >= kColorSampleTimeoutMs) {
    endColorAutotune("color samples stopped; previous calibration kept", true);
  }
#endif
  updateSensor(now);
#ifdef BALLPOINT_GAME
  const auto effectsAt = millis();
  if (updateGameStack(effectsAt)) FastLED.show();
  gameSounds.update(effectsAt, gameStackLight.victoryDanceFinished(effectsAt));
  serviceAudio(effectsAt);
#endif
  pollQuickStatus(millis());
  delay(1);
}
