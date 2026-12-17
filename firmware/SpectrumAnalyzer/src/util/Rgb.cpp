#include "Rgb.h"

#include <cmath>

namespace {

float clamp01(float x) { return x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x); }

uint8_t toByte(float x) { return static_cast<uint8_t>(clamp01(x) * 255.0f + 0.5f); }

// evenHue's table: the hueToRgb hue reached at t = k / kEvenHueSteps. Made by
// working out the perceived hue (CIELAB, LED values taken as linear light) all the
// way round hueToRgb's wheel, then picking points that are equally far apart in
// perceived hue. Steps under 1/36 are short where the eye sees the hue change
// quickly (red to orange, blue to magenta) and long where it hardly changes.
constexpr int kEvenHueSteps = 36;
constexpr float kEvenHueTable[kEvenHueSteps + 1] = {
    0.00000f, 0.01792f, 0.03606f, 0.05589f, 0.07914f, 0.10881f, 0.15078f, 0.20706f,
    0.25786f, 0.30528f, 0.34353f, 0.37317f, 0.40386f, 0.43275f, 0.45942f, 0.48447f,
    0.50833f, 0.52778f, 0.54375f, 0.55769f, 0.57053f, 0.58297f, 0.59556f, 0.60878f,
    0.62319f, 0.63908f, 0.65614f, 0.69108f, 0.76283f, 0.84869f, 0.90625f, 0.93844f,
    0.95942f, 0.97436f, 0.98556f, 0.99403f, 1.00000f};

}  // namespace

float evenHue(float t) {
  t -= std::floor(t);                     // wrap into 0..1
  const float x = t * kEvenHueSteps;
  int k = static_cast<int>(x);
  if (k >= kEvenHueSteps) k = kEvenHueSteps - 1;   // rounding at t just under 1
  const float f = x - static_cast<float>(k);
  const float hue = kEvenHueTable[k] + (kEvenHueTable[k + 1] - kEvenHueTable[k]) * f;
  return hue >= 1.0f ? 0.0f : hue;
}

Rgb rainbowRgb(float t) { return hueToRgb(evenHue(t)); }

Rgb hueToRgb(float hue) {
  hue -= std::floor(hue);                // wrap into 0..1
  const float h6 = hue * 6.0f;
  const int sector = static_cast<int>(h6) % 6;
  const float f = h6 - std::floor(h6);   // position within the sector
  switch (sector) {
    case 0: return Rgb{255, toByte(f), 0};          // red -> yellow
    case 1: return Rgb{toByte(1 - f), 255, 0};      // yellow -> green
    case 2: return Rgb{0, 255, toByte(f)};          // green -> cyan
    case 3: return Rgb{0, toByte(1 - f), 255};      // cyan -> blue
    case 4: return Rgb{toByte(f), 0, 255};          // blue -> magenta
    default: return Rgb{255, 0, toByte(1 - f)};     // magenta -> red
  }
}

Rgb lerp(const Rgb& a, const Rgb& b, float t) {
  t = clamp01(t);
  auto mix = [t](uint8_t x, uint8_t y) {
    return static_cast<uint8_t>(x + (static_cast<float>(y) - x) * t + 0.5f);
  };
  return Rgb{mix(a.r, b.r), mix(a.g, b.g), mix(a.b, b.b)};
}

Rgb scale(const Rgb& c, float level) {
  level = clamp01(level);
  return Rgb{static_cast<uint8_t>(c.r * level + 0.5f), static_cast<uint8_t>(c.g * level + 0.5f),
             static_cast<uint8_t>(c.b * level + 0.5f)};
}
