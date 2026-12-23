#pragma once

#include "../ballpoint_game.h"
#include "LedMeter.h"
#include "stack_light.h"

namespace ballpoint {

class GameStackLight {
 public:
  static constexpr uint8_t kPixelCount = kStackLightPixelCount;

  explicit GameStackLight(CRGB (&pixels)[kPixelCount]) {
    // Pixel zero is at the top of the stack. Fill from the bottom.
    initMeter(&meter_, "BallPoint stack", pixels, kPixelCount - 1, 0);
  }

  void setBrightness(uint8_t brightness) {
    brightness_ = brightness;
    drawn_ = false;
    drawnFlashPhase_ = kFlashPhases;
  }

  uint8_t brightness() const { return brightness_; }

  void reset() {
    flashCount_ = 0;
    flashHead_ = 0;
    victory_ = false;
    drawn_ = false;
  }

  void flashBall(CRGB color, uint32_t now) {
    if (victory_ || flashCount_ == kFlashQueueSize) return;
    if (flashCount_ == 0) beginBallFlash(now);
    ballFlashes_[(flashHead_ + flashCount_) % kFlashQueueSize] = color;
    ++flashCount_;
  }

  void startVictory(::Team winner, uint32_t now) {
    const CRGB color = winner == RED ? CRGB::Red : CRGB::Blue;
    configureMeter(&meter_, kPixelCount, kPixelCount, color, CRGB::Black);
    victory_ = true;
    victoryAt_ = now;
    drawn_ = false;
  }

  bool victoryDanceFinished(uint32_t now) const {
    return victory_ && flashCount_ == 0 && now - victoryAt_ >= kVictoryDurationMs;
  }

  bool update(const BallpointConfig& config, const BallScoring& score, uint32_t now, bool force = false,
              bool modePreview = false) {
    if (flashCount_ != 0) {
      advanceBallFlash(now);
      if (flashCount_ != 0) return drawBallFlash(now, force);
    }
    const bool changed = !victory_ && (modePreview ? setMode(config.team) : setScore(config, score));
    // Derive the phase from the victory event so a late loop cannot shift the cadence.
    const bool on = !victory_ || victoryDanceFinished(now) ||
                    ((now - victoryAt_) / kVictoryFlashIntervalMs) % 2 == 0;
    return drawMeter(on, force || changed);
  }

 private:
  bool drawMeter(bool on, bool refresh) {
    if (drawn_ && !refresh && on == lastOn_) return false;

    if (on) {
      updateLedMeter(&meter_);
      for (uint8_t i = 0; i < kPixelCount; ++i) meter_.leds[i].nscale8(brightness_);
    } else {
      fill_solid(meter_.leds, kPixelCount, CRGB::Black);
    }
    drawn_ = true;
    lastOn_ = on;
    return true;
  }

  static constexpr uint32_t kVictoryFlashIntervalMs = 333;
  static constexpr uint32_t kVictoryDurationMs = 20000;
  static constexpr uint32_t kFlashIntervalMs = 100;
  static constexpr uint8_t kFlashPhases = 4;
  static constexpr uint8_t kFlashQueueSize = 8;

  void beginBallFlash(uint32_t now) {
    flashAt_ = now;
    drawnFlashPhase_ = kFlashPhases;
  }

  void advanceBallFlash(uint32_t now) {
    if (now - flashAt_ < kFlashPhases * kFlashIntervalMs) return;
    --flashCount_;
    flashHead_ = (flashHead_ + 1) % kFlashQueueSize;
    if (flashCount_ != 0) {
      beginBallFlash(now);
      return;
    }
    if (victory_) victoryAt_ = now;
    drawn_ = false;
  }

  bool drawBallFlash(uint32_t now, bool force) {
    const uint8_t phase = (now - flashAt_) / kFlashIntervalMs;
    if (!force && phase == drawnFlashPhase_) return false;
    drawnFlashPhase_ = phase;
    CRGB color = phase % 2 != 0 ? ballFlashes_[flashHead_] : CRGB(CRGB::Black);
    fill_solid(meter_.leds, kPixelCount, color.nscale8(brightness_));
    return true;
  }

  bool setScore(const BallpointConfig& config, const BallScoring& score) {
    int value = score.total();
    int maximum = config.scoreToWin;
    const CRGB foreground = config.team == RED ? CRGB::Red : CRGB::Blue;
    CRGB background = CRGB::Black;
    if (config.team == NEUTRAL) {
      background = CRGB::Red;
      value = score.blue();
      maximum = score.blue() + score.red();
      if (maximum == 0) {
        value = 1;
        maximum = 2;
      }
    }

    return setMeter(value, maximum, foreground, background);
  }

  bool setMode(::Team team) {
    const CRGB color = team == RED ? CRGB::Red : CRGB::Blue;
    const bool split = team == NEUTRAL;
    return setMeter(1, split ? 2 : 1, color, split ? CRGB::Red : CRGB::Black);
  }

  bool setMeter(int value, int maximum, CRGB foreground, CRGB background) {
    if (value == meter_.val && maximum == meter_.max_val &&
        foreground == meter_.fgColor && background == meter_.bgColor) return false;
    configureMeter(&meter_, maximum, value, foreground, background);
    return true;
  }

  LedMeter meter_{};
  CRGB ballFlashes_[kFlashQueueSize]{};
  uint32_t flashAt_ = 0;
  uint8_t flashHead_ = 0;
  uint8_t flashCount_ = 0;
  uint8_t drawnFlashPhase_ = kFlashPhases;
  uint8_t brightness_ = kStackLightBrightness;
  uint32_t victoryAt_ = 0;
  bool victory_ = false;
  bool drawn_ = false;
  bool lastOn_ = false;
};

}  // namespace ballpoint
