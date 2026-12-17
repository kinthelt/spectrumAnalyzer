#include "ColourCorrection.h"

namespace colour_correction {

namespace {
constexpr uint8_t kFormatVersion = 1;

bool inRange(uint8_t p) { return p >= config::kMinCorrectionPercent && p <= config::kMaxCorrectionPercent; }

uint8_t scaled(uint8_t value, uint8_t percent) {
  return static_cast<uint8_t>((static_cast<unsigned>(value) * percent + 50) / 100);
}
}  // namespace

std::string validate(const ColourCorrection& c) {
  if (!inRange(c.red) || !inRange(c.green) || !inRange(c.blue)) {
    return "Each colour must be " + std::to_string(config::kMinCorrectionPercent) + "% to " +
           std::to_string(config::kMaxCorrectionPercent) + "%.";
  }
  return "";
}

Rgb apply(const ColourCorrection& c, const Rgb& colour) {
  return Rgb{scaled(colour.r, c.red), scaled(colour.g, c.green), scaled(colour.b, c.blue)};
}

// Layout: version, red, green, blue (percent).
void encode(const ColourCorrection& c, uint8_t* out) {
  out[0] = kFormatVersion;
  out[1] = c.red;
  out[2] = c.green;
  out[3] = c.blue;
}

bool decode(const uint8_t* in, size_t length, ColourCorrection* out) {
  if (length != kEncodedSize || in[0] != kFormatVersion) return false;
  ColourCorrection c;
  c.red = in[1];
  c.green = in[2];
  c.blue = in[3];
  if (!validate(c).empty()) return false;
  *out = c;
  return true;
}

}  // namespace colour_correction
