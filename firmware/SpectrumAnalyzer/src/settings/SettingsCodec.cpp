#include "SettingsCodec.h"

namespace settings_codec {

// Layout (version 2; version 1 is bytes 0-10 only):
//   0  version
//   1  mode
//   2  spectrum colour
//   3  on (0/1)
//   4  brightness
//   5  colour A r, g, b
//   8  colour B r, g, b
//  11  rainbow shift                    (version 2)
//  12  rainbow seconds, low byte, high byte
//  14  scanner tenths of a second
//  15  scanner motion
//  16  scanner follows music (0/1)

void encode(const LightSettings& s, uint8_t* out) {
  out[0] = kVersion;
  out[1] = static_cast<uint8_t>(s.mode);
  out[2] = static_cast<uint8_t>(s.spectrumColour);
  out[3] = s.on ? 1 : 0;
  out[4] = s.brightness;
  out[5] = s.colourA.r;
  out[6] = s.colourA.g;
  out[7] = s.colourA.b;
  out[8] = s.colourB.r;
  out[9] = s.colourB.g;
  out[10] = s.colourB.b;
  out[11] = static_cast<uint8_t>(s.rainbowShift);
  out[12] = static_cast<uint8_t>(s.rainbowSeconds & 0xFF);
  out[13] = static_cast<uint8_t>(s.rainbowSeconds >> 8);
  out[14] = s.scannerTenths;
  out[15] = static_cast<uint8_t>(s.scannerMotion);
  out[16] = s.scannerFollowsMusic ? 1 : 0;
}

bool decode(const uint8_t* data, size_t length, LightSettings* out) {
  if (length < 1) return false;
  const bool v1 = data[0] == 1 && length == kVersion1Size;
  const bool v2 = data[0] == 2 && length == kEncodedSize;
  if (!v1 && !v2) return false;
  if (data[1] >= kModeCount || data[2] >= kSpectrumColourCount || data[3] > 1) return false;

  LightSettings s;   // version 1: the rest stay at their defaults (today's behaviour)
  s.mode = static_cast<Mode>(data[1]);
  s.spectrumColour = static_cast<SpectrumColour>(data[2]);
  s.on = data[3] == 1;
  s.brightness = data[4];
  s.colourA = Rgb{data[5], data[6], data[7]};
  s.colourB = Rgb{data[8], data[9], data[10]};
  if (v2) {
    const uint16_t seconds = static_cast<uint16_t>(data[12] | (data[13] << 8));
    if (data[11] >= kRainbowShiftCount || seconds < config::kMinRainbowSeconds ||
        seconds > config::kMaxRainbowSeconds || data[14] < config::kMinScannerTenths ||
        data[14] > config::kMaxScannerTenths || data[15] >= kScannerMotionCount || data[16] > 1) {
      return false;
    }
    s.rainbowShift = static_cast<RainbowShift>(data[11]);
    s.rainbowSeconds = seconds;
    s.scannerTenths = data[14];
    s.scannerMotion = static_cast<ScannerMotion>(data[15]);
    s.scannerFollowsMusic = data[16] == 1;
  }
  *out = s;
  return true;
}

}  // namespace settings_codec
