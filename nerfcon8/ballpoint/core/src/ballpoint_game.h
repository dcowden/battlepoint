#pragma once

#include <stdint.h>

#include "Teams.h"
#include "ball_passage.h"
#include "conveyor_speed.h"
#include "espnow_tile_protocol.h"
#include "panel_protocol.h"

namespace ballpoint {

constexpr uint32_t kChuteBlockageMs = 3000;
enum class GameEnd { None, Victory, ChuteBlocked };

struct BallpointConfig {
  ::Team team;
  double minRpm;
  bool localSwitchEnabled;
  uint16_t scoreToWin;
};

constexpr int16_t kPanelSpeedMax = 1000;
struct PanelReadings {
  int16_t scoreToWin = panel::kUnavailable;
  int16_t speed = panel::kUnavailable;
  int16_t team = panel::kUnavailable;
};

class ControlPanel {
 public:
  explicit ControlPanel(const BallpointConfig& defaults) : defaults_(defaults) {}

  BallpointConfig read(const PanelReadings& readings = {}) const {
    BallpointConfig settings = defaults_;
    if (readings.speed >= 0) {
      const int16_t speed = readings.speed < kPanelSpeedMax ? readings.speed : kPanelSpeedMax;
      settings.minRpm = kGameSpeedFloorLowRpm +
                        (kGameSpeedFloorHighRpm - kGameSpeedFloorLowRpm) * speed / kPanelSpeedMax;
    }
    if (readings.scoreToWin >= 1 && readings.scoreToWin <= 99) settings.scoreToWin = readings.scoreToWin;
    switch (readings.team) {
      case -1: settings.team = RED; break;
      case 0: settings.team = NEUTRAL; break;
      case 1: settings.team = BLU; break;
    }
    return settings;
  }

 private:
  const BallpointConfig defaults_;
};

class ConveyorInputs {
 public:
  ConveyorInputs(::Team team, bool localEnabled, bool localPressed)
      : team_(team), available_(localEnabled), active_(localEnabled && localPressed) {}

  void addTile(TileState state) {
    if (state == TileState::Unavailable) return;
    ++available_;
    if (team_ == RED) active_ += state == TileState::Red;
    if (team_ == BLU) active_ += state == TileState::Blue;
    if (team_ == NEUTRAL) {
      active_ += state == TileState::Red || state == TileState::Blue || state == TileState::Both ||
                 state == kMagnetOnly;
    }
  }

  uint16_t available() const { return available_; }
  uint16_t active() const { return active_; }
  double targetRpm(double minRpm) const {
    constexpr uint16_t fullSpeedTriggers = 3;
    if (active_ == 0 || !(minRpm >= kGameSpeedFloorLowRpm && minRpm <= kGameSpeedFloorHighRpm)) return 0.0;
    if (active_ >= fullSpeedTriggers) return kConveyorMaxRpm;
    return minRpm + (kConveyorMaxRpm - minRpm) * (active_ - 1) / (fullSpeedTriggers - 1);
  }

 private:
  ::Team team_;
  uint16_t available_;
  uint16_t active_;
};

class RoundStart {
 public:
  void wait() { waiting_ = true; }
  bool waiting() const { return waiting_; }

  bool update(bool pressed, bool allowed) {
    const bool newPress = pressed && !wasPressed_;
    wasPressed_ = pressed;
    if (!waiting_ || !newPress || !allowed) return false;
    waiting_ = false;
    return true;
  }

 private:
  bool waiting_ = true;
  bool wasPressed_ = true;
};

inline TeamColor scoringColor(BallColor color) {
  switch (color) {
    case BallColor::Red: return COLOR_RED;
    case BallColor::Blue: return COLOR_BLUE;
    case BallColor::Yellow: return COLOR_GREEN;  // Yellow-green reference ball in the feed sensor.
    case BallColor::Unknown: return COLOR_BLUE;
  }
  return COLOR_BLACK;
}

class BallScoring {
 public:
  static bool accepts(::Team team, TeamColor color) {
    switch (team) {
      case RED: return color == COLOR_RED || color == COLOR_GREEN;
      case BLU: return color == COLOR_BLUE || color == COLOR_GREEN;
      case NEUTRAL: return color == COLOR_RED || color == COLOR_BLUE;
      default: return false;
    }
  }

  bool recordBall(::Team team, TeamColor color) {
    if (finished() || !accepts(team, color)) return false;
    if (total_ < UINT16_MAX) {
      ++total_;
      if (color == COLOR_RED) {
        ++red_;
        lastScoringTeam_ = RED;
      }
      if (color == COLOR_BLUE) {
        ++blue_;
        lastScoringTeam_ = BLU;
      }
    }
    return true;
  }

  bool updateVictory(uint16_t target) {
    if (finished() || target == 0 || total_ < target) return false;
    end_ = GameEnd::Victory;
    return true;
  }

  bool updateBlockage(bool occupied, uint32_t now) {
    if (finished()) return false;
    if (!occupied) {
      resetBlockageTimer();
      return false;
    }
    if (!timingBlockage_) {
      timingBlockage_ = true;
      blockedSince_ = now;
    }
    if (now - blockedSince_ < kChuteBlockageMs) return false;
    end_ = GameEnd::ChuteBlocked;
    return true;
  }

  void resetBlockageTimer() { timingBlockage_ = false; }
  uint16_t total() const { return total_; }
  uint16_t red() const { return red_; }
  uint16_t blue() const { return blue_; }
  bool won() const { return end_ == GameEnd::Victory; }
  bool finished() const { return end_ != GameEnd::None; }
  GameEnd endReason() const { return end_; }
  ::Team winner(::Team team) const {
    if (!won()) return NEUTRAL;
    if (team != NEUTRAL) return team;
    if (red_ == blue_) return lastScoringTeam_;
    return red_ > blue_ ? RED : BLU;
  }

 private:
  uint16_t total_ = 0;
  uint16_t red_ = 0;
  uint16_t blue_ = 0;
  ::Team lastScoringTeam_ = NEUTRAL;
  GameEnd end_ = GameEnd::None;
  bool timingBlockage_ = false;
  uint32_t blockedSince_ = 0;
};

// Returns true when the effective team changes and a new round begins.
inline bool applyPanelConfiguration(BallpointConfig& active, const BallpointConfig& panel, BallScoring& score) {
  const bool newRound = active.team != panel.team;
  active = panel;
  if (newRound) score = {};
  return newRound;
}

}  // namespace ballpoint
