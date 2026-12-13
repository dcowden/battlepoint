#pragma once

#include <stdint.h>

#include "Teams.h"
#include "ball_passage.h"
#include "conveyor_speed.h"
#include "espnow_tile_protocol.h"

namespace ballpoint {

struct BallpointConfig {
  ::Team team;
  double maxRpm;
  bool localSwitchEnabled;
  uint16_t scoreToWin;
};

class ControlPanel {
 public:
  explicit ControlPanel(const BallpointConfig& defaults) : settings_(defaults) {}

  void setMaxRpm(double rpm) { settings_.maxRpm = rpm; }
  BallpointConfig read() const { return settings_; }

 private:
  BallpointConfig settings_;
};

inline void applyPanelConfiguration(BallpointConfig& active, const BallpointConfig& panel) {
  active = panel;
}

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
  double targetRpm(double maxRpm) const {
    constexpr double minRpm = kConveyorPotMinRpm;
    if (active_ == 0 || !(maxRpm >= minRpm)) return 0.0;
    if (active_ == 1) return minRpm;
    if (active_ >= available_) return maxRpm;
    return minRpm + (maxRpm - minRpm) * (active_ - 1) / (available_ - 1);
  }

 private:
  ::Team team_;
  uint16_t available_;
  uint16_t active_;
};

inline TeamColor scoringColor(BallColor color) {
  switch (color) {
    case BallColor::Red: return COLOR_RED;
    case BallColor::Blue: return COLOR_BLUE;
    case BallColor::Yellow: return COLOR_GREEN;  // Yellow-green reference ball in the feed sensor.
    default: return COLOR_BLACK;
  }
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
    if (won_ || !accepts(team, color)) return false;
    if (total_ < UINT16_MAX) ++total_;
    return true;
  }

  bool updateVictory(uint16_t target) {
    if (won_ || target == 0 || total_ < target) return false;
    won_ = true;
    return true;
  }

  uint16_t total() const { return total_; }
  bool won() const { return won_; }

 private:
  uint16_t total_ = 0;
  bool won_ = false;
};

}  // namespace ballpoint
