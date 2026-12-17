// The rainbow: Rainbow mode, and the colour of the spectrum modes when set to rainbow.
//
//   All at once  the whole strip one colour, moving round the colour wheel
//   Sweep        kRainbowSweepSpan of the wheel spread along the strip, the colours
//                travelling from the bass end to the treble end
// One trip round the wheel takes settings.rainbowSeconds. Colours come from
// rainbowRgb (FastLED's rainbow), which gives red and orange a quarter of the wheel.
#pragma once

#include <cmath>

#include "../config/Config.h"
#include "LightMode.h"

// Where the rainbow is on the colour wheel (0..1). It is advanced by the time
// since the last frame at the current speed, so changing the speed changes the
// pace without making the colours jump.
class RainbowClock {
 public:
  void reset(uint32_t nowMillis) {
    lastMillis_ = nowMillis;
    phase_ = 0.0f;
  }
  // Moves on to nowMillis and returns the new position.
  float advance(uint32_t nowMillis, uint16_t cycleSeconds) {
    const float dt = static_cast<float>(nowMillis - lastMillis_) / 1000.0f;
    lastMillis_ = nowMillis;
    const float seconds = cycleSeconds > 0 ? cycleSeconds : 1.0f;
    phase_ += dt / seconds;
    phase_ -= std::floor(phase_);   // stays 0..1, so it never loses precision
    return phase_;
  }
  float phase() const { return phase_; }

 private:
  uint32_t lastMillis_ = 0;
  float phase_ = 0.0f;
};

// Colour of LED i (of count; LED 0 is the bass end) at rainbow position phase.
inline Rgb rainbowColour(RainbowShift shift, float phase, int i, int count) {
  float hue = phase;
  if (shift == RainbowShift::Sweep && count > 1) {
    // LEDs further from the bass end show colours the bass end showed earlier, so
    // each colour travels towards the treble end as phase grows.
    hue -= config::kRainbowSweepSpan * static_cast<float>(i) / static_cast<float>(count - 1);
    hue -= std::floor(hue);
  }
  return rainbowRgb(hue);
}

class RainbowMode : public LightMode {
 public:
  void reset(uint32_t nowMillis) override { clock_.reset(nowMillis); }
  void render(const RenderContext& ctx, Rgb* out, int count) override {
    const float phase = clock_.advance(ctx.nowMillis, ctx.settings.rainbowSeconds);
    for (int i = 0; i < count; ++i) out[i] = rainbowColour(ctx.settings.rainbowShift, phase, i, count);
  }

 private:
  RainbowClock clock_;
};
