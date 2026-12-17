// Colour correction: each channel's output turned down to a percentage, to suit
// the room. Light seen bouncing off a coloured wall is tinted by it (a blue-green
// wall makes red look short-lived in the rainbow, since a little green soon
// outshines it), and lowering the channels the wall favours evens that out.
//
// Set on the web page's Settings > Colour correction; kept in flash apart from the
// light settings, like the strip setup: one for the whole device, not in presets,
// kept by "Reset settings". The colours chosen on the page and in the Home apps
// are stored as chosen; only what is sent to the strip is corrected (every mode,
// not the firmware update colours). Plain C++, unit-tested on a PC.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "../config/Config.h"
#include "../util/Rgb.h"

struct ColourCorrection {
  uint8_t red = 100, green = 100, blue = 100;   // percent of full output

  bool none() const { return red == 100 && green == 100 && blue == 100; }
  bool operator==(const ColourCorrection& o) const { return red == o.red && green == o.green && blue == o.blue; }
  bool operator!=(const ColourCorrection& o) const { return !(*this == o); }
};

namespace colour_correction {

// "" if usable, otherwise what's wrong, worded for the web page.
std::string validate(const ColourCorrection& c);

// The colour as sent to the strip: each channel times its percentage, rounded.
Rgb apply(const ColourCorrection& c, const Rgb& colour);

// Flash format (versioned, so later firmware can still read it).
constexpr size_t kEncodedSize = 4;
void encode(const ColourCorrection& c, uint8_t* out);
// False if the bytes aren't a valid correction (then out is left alone).
bool decode(const uint8_t* in, size_t length, ColourCorrection* out);

}  // namespace colour_correction
