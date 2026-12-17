// 8-bit RGB colour and the small amount of colour maths the modes need.
// Plain C++ so modes can be unit-tested on a PC.
#pragma once

#include <cstdint>

struct Rgb {
  uint8_t r = 0, g = 0, b = 0;
  bool operator==(const Rgb& o) const { return r == o.r && g == o.g && b == o.b; }
  bool operator!=(const Rgb& o) const { return !(*this == o); }
};

// The rainbow's colour at hue 0..1 (wraps at 1), shaped like FastLED's
// hsv2rgb_rainbow (the conversion behind CHSV and fill_rainbow): eight equal steps
// red, orange, yellow, green, aqua, blue, purple, pink, so red to yellow takes a
// quarter of the wheel, and the overall brightness stays fairly even (orange is
// 171,85,0, not 255,128,0). Red 0, green 3/8, blue 5/8. Smooth between FastLED's
// 256 hues, so a slow rainbow never steps.
Rgb rainbowRgb(float hue);

// Straight-line blend: t = 0 gives a, t = 1 gives b. t is clamped to 0..1.
Rgb lerp(const Rgb& a, const Rgb& b, float t);

// Scales a colour by level 0..1 (clamped).
Rgb scale(const Rgb& c, float level);
