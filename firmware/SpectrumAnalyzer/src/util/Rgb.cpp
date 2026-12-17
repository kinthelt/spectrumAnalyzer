#include "Rgb.h"

#include <cmath>

namespace {

float clamp01(float x) { return x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x); }

uint8_t toByte(float x) { return static_cast<uint8_t>(clamp01(x) * 255.0f + 0.5f); }

}  // namespace

Rgb rainbowRgb(float hue) {
  // FastLED's hsv2rgb_rainbow (MIT licence) at full saturation and value, with its
  // 8-bit steps made continuous: "third" rises 0..85 and "two thirds" 0..170
  // across each eighth of the wheel.
  hue -= std::floor(hue);                // wrap into 0..1
  const float h8 = hue * 8.0f;
  const int section = static_cast<int>(h8) % 8;
  const float f = h8 - std::floor(h8);   // position within the section
  const float third = 85.0f * f, twoThirds = 170.0f * f;
  auto b = [](float v) { return toByte(v / 255.0f); };
  switch (section) {
    case 0: return Rgb{b(255 - third), b(third), 0};            // red -> orange
    case 1: return Rgb{171, b(85 + third), 0};                  // orange -> yellow
    case 2: return Rgb{b(171 - twoThirds), b(170 + third), 0};  // yellow -> green
    case 3: return Rgb{0, b(255 - third), b(third)};            // green -> aqua
    case 4: return Rgb{0, b(171 - twoThirds), b(85 + twoThirds)};  // aqua -> blue
    case 5: return Rgb{b(third), 0, b(255 - third)};            // blue -> purple
    case 6: return Rgb{b(85 + third), 0, b(171 - third)};       // purple -> pink
    default: return Rgb{b(170 + third), 0, b(85 - third)};      // pink -> red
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
