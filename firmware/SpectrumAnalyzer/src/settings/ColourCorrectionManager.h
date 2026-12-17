// Keeps the colour correction (ColourCorrection) in flash under "colour".
// Changes apply at once; they are saved a few seconds after the last one
// (kSaveDelayMillis), so dragging a slider doesn't wear the flash with dozens of
// writes. "Reset settings" leaves it alone, like the strip setup.
// Not thread-safe: main loop only. Plain C++ apart from the SettingsStore it is
// given, so it is unit-tested.
#pragma once

#include <cstdint>
#include <string>

#include "ColourCorrection.h"
#include "SettingsStore.h"

class ColourCorrectionManager {
 public:
  static constexpr uint32_t kSaveDelayMillis = 5000;

  explicit ColourCorrectionManager(SettingsStore& store) : store_(store) {}

  // Reads it from flash (missing or unreadable: no correction).
  void begin();

  const ColourCorrection& current() const { return current_; }

  // A change from the web page. Returns "" (applies now, saved later) or what's
  // wrong (then nothing changes).
  std::string change(const ColourCorrection& next, uint32_t nowMillis);

  // Writes a pending change once the save delay has passed. Call every loop.
  void tick(uint32_t nowMillis);
  // Writes a pending change now (just before a restart).
  void flush();
  bool hasUnsavedChanges() const { return dirty_; }

 private:
  bool write();

  SettingsStore& store_;
  ColourCorrection current_;
  ColourCorrection saved_;
  bool dirty_ = false;
  uint32_t lastChangeMillis_ = 0;
};
