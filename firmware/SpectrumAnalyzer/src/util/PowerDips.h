// Counts restarts caused by a power dip (the ESP32's brownout reset), kept in
// flash and shown on the Status page, so dips during normal running show up.
//
// A brownout reset means the supply fell below what the ESP32 needs, e.g. the
// strip switching on bright while Wi-Fi starts. Switching off and on very
// quickly at the plug can also end as a brownout reset, so a few dips after
// doing that are expected.
// Plain C++ apart from the SettingsStore it is given, so it is unit-tested on a PC.
#pragma once

#include <cstdint>

#include "../settings/SettingsStore.h"

class PowerDips {
 public:
  explicit PowerDips(SettingsStore& store) : store_(store) {}

  // Call once at boot. thisStartWasDip: the reset reason was a brownout.
  void begin(bool thisStartWasDip);

  uint32_t count() const { return count_; }            // all dips so far
  bool thisStartWasDip() const { return thisStart_; }  // this start followed one

 private:
  static constexpr const char* kKey = "dips";   // 4 bytes, little-endian count
  SettingsStore& store_;
  uint32_t count_ = 0;
  bool thisStart_ = false;
};
