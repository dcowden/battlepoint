#pragma once

#include "../ballpoint_game.h"

namespace ballpoint {

enum class DfPlayerOp : uint8_t {
  None = 0, Play = 0x03, Volume = 0x06, Loop = 0x08, SelectSource = 0x09,
  Stop = 0x16, DisableLoop = 0x19, EnableDac = 0x1A, QuerySd = 0x48,
};

struct DfPlayerCommand {
  constexpr DfPlayerCommand(DfPlayerOp op = DfPlayerOp::None, uint16_t value = 0) : op(op), value(value) {}

  DfPlayerOp op;
  uint16_t value;
};

class DfPlayerPlayback {
 public:
  static constexpr uint8_t kVolume = 15;

  void begin(uint32_t now) {
    lastCommandAt_ = now;
    gapMs_ = kStartupWaitMs;
  }

  void play(uint16_t track, bool repeat = false) {
    pending_ = {repeat ? DfPlayerOp::Loop : DfPlayerOp::Play, track};
  }

  void stop() { pending_ = {DfPlayerOp::Stop, 0}; }
  bool ready() const { return stage_ == Stage::Ready; }
  bool looping() const { return looping_; }

  void cardReady() {
    if (stage_ != Stage::FindCard) return;
    stage_ = Stage::SelectSd;
    gapMs_ = kCommandGapMs;
  }

  void cardUnavailable() {
    stage_ = Stage::FindCard;
    looping_ = false;
    gapMs_ = kProbeIntervalMs;
  }

  void deferAfterDiagnostics(uint32_t now) {
    lastCommandAt_ = now;
    if (gapMs_ < kCommandGapMs) gapMs_ = kCommandGapMs;
  }

  bool next(uint32_t now, DfPlayerCommand& command) {
    if (now - lastCommandAt_ < gapMs_) return false;
    switch (stage_) {
      case Stage::FindCard:
        return send(now, command, {DfPlayerOp::QuerySd, 0}, kProbeIntervalMs);
      case Stage::SelectSd:
        stage_ = Stage::EnableDac;
        return send(now, command, {DfPlayerOp::SelectSource, 2}, 250);
      case Stage::EnableDac:
        stage_ = Stage::SetVolume;
        return send(now, command, {DfPlayerOp::EnableDac, 0});
      case Stage::SetVolume:
        stage_ = Stage::Ready;
        return send(now, command, {DfPlayerOp::Volume, kVolume}, 100);
      case Stage::Ready:
        break;
    }

    if (pending_.op == DfPlayerOp::None) return false;
    if (looping_ && pending_.op != DfPlayerOp::Loop) {
      looping_ = false;
      return send(now, command, {DfPlayerOp::DisableLoop, 1});
    }
    const auto requested = pending_;
    pending_ = {};
    looping_ = requested.op == DfPlayerOp::Loop;
    return send(now, command, requested);
  }

 private:
  enum class Stage { FindCard, SelectSd, EnableDac, SetVolume, Ready };
  static constexpr uint32_t kStartupWaitMs = 3500;
  static constexpr uint32_t kProbeIntervalMs = 1000;
  static constexpr uint32_t kCommandGapMs = 50;

  bool send(uint32_t now, DfPlayerCommand& command, DfPlayerCommand value, uint32_t gap = kCommandGapMs) {
    command = value;
    lastCommandAt_ = now;
    gapMs_ = gap;
    return true;
  }

  Stage stage_ = Stage::FindCard;
  DfPlayerCommand pending_{};
  uint32_t lastCommandAt_ = 0;
  uint32_t gapMs_ = 0;
  bool looping_ = false;
};

class GameSounds {
 public:
  static constexpr uint16_t kFirstAmbientTrack = 18;
  static constexpr uint16_t kLastAmbientTrack = 25;

  explicit GameSounds(DfPlayerPlayback& player) : player_(player) {}

  void intermission(uint16_t ambient) {
    ending_ = GameEnd::None;
    player_.play(ambient, true);
  }

  bool readyForRound() const { return ending_ == GameEnd::None; }
  void start() { player_.play(kMissionStartedTrack); }

  void scored(TeamColor color) {
    player_.play(color == COLOR_GREEN ? kGreenBallScoredTrack : kBallScoredTrack);
  }

  void end(GameEnd reason, uint32_t now, bool winningHit, uint16_t ambient) {
    ending_ = reason;
    phaseAt_ = now;
    ambient_ = ambient;
    endCueSent_ = false;
    hitDelayMs_ = winningHit ? kWinningHitMs : 0;
  }

  void update(uint32_t now, bool victoryDanceFinished) {
    if (ending_ == GameEnd::None) return;
    if (!endCueSent_) {
      if (now - phaseAt_ < hitDelayMs_) return;
      player_.play(kGameOverTrack);
      endCueSent_ = true;
      phaseAt_ = now;
      return;
    }
    if (ending_ == GameEnd::Victory ? !victoryDanceFinished : now - phaseAt_ < kGameOverClipMs) return;
    intermission(ambient_);
  }

 private:
  static constexpr uint16_t kMissionStartedTrack = 11;
  static constexpr uint16_t kGameOverTrack = 14;
  static constexpr uint16_t kBallScoredTrack = 50;
  static constexpr uint16_t kGreenBallScoredTrack = 51;
  // Allow the longer hit and the game-over announcement to clear the player.
  static constexpr uint32_t kWinningHitMs = 1650;
  static constexpr uint32_t kGameOverClipMs = 2200;

  DfPlayerPlayback& player_;
  GameEnd ending_ = GameEnd::None;
  uint32_t phaseAt_ = 0;
  uint32_t hitDelayMs_ = 0;
  uint16_t ambient_ = 0;
  bool endCueSent_ = false;
};

}  // namespace ballpoint
