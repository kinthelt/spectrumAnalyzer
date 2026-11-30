// What the strip is set to: mode, colours, brightness, on/off.
// Plain C++ (no Arduino headers) so it can be unit-tested on a PC.
#pragma once

#include <cstdint>

#include "../config/Config.h"
#include "../util/Rgb.h"

// Numbers are stored in flash: never renumber, only append.
enum class Mode : uint8_t {
  SpectrumSnappy = 0,
  SpectrumSmooth = 1,
  Solid = 2,
  Gradient = 3,
  Rainbow = 4,
  Twinkle = 5,
  Scanner = 6,   // Larson scanner: an eye of light sweeping back and forth
};
constexpr uint8_t kModeCount = 7;

// How the spectrum modes are coloured. Stored in flash: only append.
enum class SpectrumColour : uint8_t {
  RainbowCycle = 0,   // whole strip one hue, slowly cycling
  Fixed = 1,          // colour A
};
constexpr uint8_t kSpectrumColourCount = 2;

// How the rainbow (Rainbow mode, and the spectrum modes' rainbow colour) moves.
// Stored in flash: only append.
enum class RainbowShift : uint8_t {
  AllAtOnce = 0,   // the whole strip one colour, moving round the colour wheel
  Sweep = 1,       // a quarter of the wheel along the strip, travelling bass end -> treble end
};
constexpr uint8_t kRainbowShiftCount = 2;

// How the scanner's eye moves. Stored in flash: only append.
enum class ScannerMotion : uint8_t {
  Bounce = 0,   // constant speed, turning sharply at each end
  Swing = 1,    // slows into each end and speeds up out of it, like a pendulum
};
constexpr uint8_t kScannerMotionCount = 2;

struct LightSettings {
  Mode mode = Mode::SpectrumSmooth;
  SpectrumColour spectrumColour = SpectrumColour::RainbowCycle;
  Rgb colourA{255, 160, 60};   // warm white-orange
  Rgb colourB{40, 80, 255};    // blue
  uint8_t brightness = config::kDefaultBrightness;   // 0-255
  bool on = true;

  // Rainbow (Rainbow mode and the spectrum modes' rainbow colour).
  RainbowShift rainbowShift = RainbowShift::AllAtOnce;
  uint16_t rainbowSeconds = config::kDefaultRainbowSeconds;   // one trip round the colour wheel

  // Scanner. Colour: colour A.
  uint8_t scannerTenths = config::kDefaultScannerTenths;   // tenths of a second per sweep, end to end
  ScannerMotion scannerMotion = ScannerMotion::Swing;
  bool scannerFollowsMusic = false;   // brightness follows the music's loudness

  bool operator==(const LightSettings& o) const {
    return mode == o.mode && spectrumColour == o.spectrumColour && colourA == o.colourA &&
           colourB == o.colourB && brightness == o.brightness && on == o.on &&
           rainbowShift == o.rainbowShift && rainbowSeconds == o.rainbowSeconds &&
           scannerTenths == o.scannerTenths && scannerMotion == o.scannerMotion &&
           scannerFollowsMusic == o.scannerFollowsMusic;
  }
  bool operator!=(const LightSettings& o) const { return !(*this == o); }
};

const char* modeName(Mode mode);                     // "spectrum-snappy", "solid", ...
bool modeFromName(const char* name, Mode* out);      // accepts the names above
const char* spectrumColourName(SpectrumColour sc);   // "rainbow", "fixed"
bool spectrumColourFromName(const char* name, SpectrumColour* out);
const char* rainbowShiftName(RainbowShift r);       // "all", "sweep"
bool rainbowShiftFromName(const char* name, RainbowShift* out);
const char* scannerMotionName(ScannerMotion m);     // "bounce", "swing"
bool scannerMotionFromName(const char* name, ScannerMotion* out);

// "RRGGBB" (optionally with a leading '#') -> colour. Returns false if malformed.
bool parseHexColour(const char* text, Rgb* out);
// Colour -> "RRGGBB" into buf (at least 7 bytes).
void formatHexColour(const Rgb& c, char* buf);
