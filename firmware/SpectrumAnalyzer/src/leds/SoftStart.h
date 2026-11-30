// Soft start: the strip fades up over config::kSoftStartMillis when the lights
// start and whenever they are switched on, instead of jumping to full current
// in one frame.
//
// Why: a bright strip switching on all at once (several amps in 10 ms, while
// Wi-Fi and Matter are busy) dipped the 5 V supply enough to reset the ESP32.
// The reset left the strip lit, so every restart dipped again: the lights
// looked frozen until switched off at the plug (0.10.5, see StripBlank.h).
//
// Only the brightness is eased; the picture is the mode's own. Brightness
// changes while on (the slider, Apple/Google Home) are not slowed.
// Plain C++, unit-tested on a PC.
#pragma once

#include <cstdint>

class SoftStart {
 public:
  explicit SoftStart(uint32_t rampMillis) : rampMillis_(rampMillis) {}

  // The brightness to use for this frame. Call once per frame, every frame.
  uint8_t apply(uint8_t brightness, bool on, uint32_t nowMillis) {
    if (!started_ || (on && !wasOn_)) rampStartMillis_ = nowMillis;   // lights start / switched on
    started_ = true;
    wasOn_ = on;
    const uint32_t elapsed = nowMillis - rampStartMillis_;
    if (rampMillis_ == 0 || elapsed >= rampMillis_) return brightness;
    return static_cast<uint8_t>(static_cast<uint32_t>(brightness) * elapsed / rampMillis_);
  }

 private:
  const uint32_t rampMillis_;
  bool started_ = false;
  bool wasOn_ = false;
  uint32_t rampStartMillis_ = 0;
};
