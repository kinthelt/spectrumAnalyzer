// Larson scanner: an eye of light (colour A, about kScannerEyeLeds wide) sweeping
// from end to end and back, leaving a tail that fades over about kScannerTailLeds.
//
//   settings.scannerTenths        time for one sweep, end to end (tenths of a second)
//   settings.scannerMotion        Bounce: constant speed, turning sharply at each end
//                                 Swing: slows into each end, like a pendulum
//   settings.scannerFollowsMusic  brightness follows the music's loudness, down to
//                                 kScannerQuietLevel in silence (the eye keeps moving)
// Plain C++, unit-tested on a PC.
#pragma once

#include "../config/Config.h"
#include "LightMode.h"

class ScannerMode : public LightMode {
 public:
  void reset(uint32_t nowMillis) override;
  void render(const RenderContext& ctx, Rgb* out, int count) override;

  // Where the eye's centre is on a strip of count LEDs, 0..count-1, at phase 0..2
  // (0 -> 1: towards the far end, 1 -> 2: back). Exposed for tests.
  static float eyePosition(ScannerMotion motion, float phase, int count);
  // Brightness factor from following the music, 1 when not following (for tests).
  float musicLevel() const { return music_; }

 private:
  static constexpr int kMaxLeds = config::kMaxLedCount;

  uint32_t lastMillis_ = 0;
  float phase_ = 0.0f;           // 0..2, see eyePosition
  float music_ = 1.0f;           // smoothed loudness factor
  float trail_[kMaxLeds] = {};   // each LED's level, 0..1, fading behind the eye
};
