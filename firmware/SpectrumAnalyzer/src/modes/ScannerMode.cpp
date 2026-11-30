#include "ScannerMode.h"

#include <cmath>

namespace {
constexpr float kMaxStepSeconds = 0.1f;   // don't jump ahead after a stall
constexpr float kPi = 3.14159265f;
}  // namespace

void ScannerMode::reset(uint32_t nowMillis) {
  lastMillis_ = nowMillis;
  phase_ = 0.0f;
  music_ = 1.0f;
  for (float& t : trail_) t = 0.0f;
}

float ScannerMode::eyePosition(ScannerMotion motion, float phase, int count) {
  if (count <= 1) return 0.0f;
  float x;   // 0..1 along the strip
  if (motion == ScannerMotion::Swing) {
    x = (1.0f - std::cos(kPi * phase)) * 0.5f;   // 0 -> 1 -> 0, slowing at each end
  } else {
    x = phase <= 1.0f ? phase : 2.0f - phase;    // 0 -> 1 -> 0 at constant speed
  }
  return x * static_cast<float>(count - 1);
}

void ScannerMode::render(const RenderContext& ctx, Rgb* out, int count) {
  if (count > kMaxLeds) count = kMaxLeds;
  float dt = static_cast<float>(ctx.nowMillis - lastMillis_) / 1000.0f;
  if (dt > kMaxStepSeconds) dt = kMaxStepSeconds;
  lastMillis_ = ctx.nowMillis;
  const LightSettings& s = ctx.settings;

  // Move the eye: one sweep (phase 0 -> 1) takes scannerTenths / 10 seconds.
  const float sweepSeconds = static_cast<float>(s.scannerTenths) / 10.0f;
  phase_ += dt / sweepSeconds;
  phase_ -= 2.0f * std::floor(phase_ / 2.0f);
  const float centre = eyePosition(s.scannerMotion, phase_, count);

  // The tail: every LED fades to ~5% (e^-3) in the time the eye takes to cross
  // kScannerTailLeds at its average speed.
  const float ledsPerSecond = count > 1 ? static_cast<float>(count - 1) / sweepSeconds : 1.0f;
  const float fade = std::exp(-3.0f * dt * ledsPerSecond / config::kScannerTailLeds);

  // The eye: full across kScannerEyeLeds, with soft one-LED edges.
  const float half = config::kScannerEyeLeds * 0.5f;
  for (int i = 0; i < count; ++i) {
    const float d = std::fabs(static_cast<float>(i) - centre);
    float eye = half + 0.5f - d;
    eye = eye < 0.0f ? 0.0f : (eye > 1.0f ? 1.0f : eye);
    trail_[i] *= fade;
    if (eye > trail_[i]) trail_[i] = eye;
  }

  // Following the music: the average spectrum level (already scaled by the
  // automatic gain), quick to rise and slower to fall; kScannerQuietLevel in silence.
  if (s.scannerFollowsMusic) {
    float target = 0.0f;
    if (ctx.audio != nullptr && !ctx.audio->silent && count > 0) {
      float sum = 0.0f;
      for (int i = 0; i < count; ++i) sum += ctx.audio->level[i];
      target = sum / static_cast<float>(count) / config::kScannerFullLevel;
      if (target > 1.0f) target = 1.0f;
    }
    const float loud = (music_ - config::kScannerQuietLevel) / (1.0f - config::kScannerQuietLevel);
    const float tau = target > loud ? config::kScannerMusicAttackSeconds : config::kScannerMusicReleaseSeconds;
    float a = dt / tau;
    if (a > 1.0f) a = 1.0f;
    const float next = loud + (target - loud) * a;
    music_ = config::kScannerQuietLevel + (1.0f - config::kScannerQuietLevel) * next;
  } else {
    music_ = 1.0f;
  }

  for (int i = 0; i < count; ++i) {
    const float level = trail_[i] * trail_[i] * music_;   // squared: the tail fades evenly to the eye
    out[i] = scale(s.colourA, level);
  }
}
