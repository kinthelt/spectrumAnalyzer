// How far each start-up got, kept in flash (key "boot"), so a start-up that
// never finished (a hang, a crash, or the power cut early) can be seen on the
// next one, even after an update was rolled back to the previous firmware.
//
// Each start-up records its firmware version and the stage it has reached;
// once it has run long enough, it records "done". Starting up and finding a
// record that isn't "done" means the previous start-up stopped at that stage.
// Plain C++ apart from the SettingsStore it is given, so it is unit-tested.
#pragma once

#include <string>

#include "../settings/SettingsStore.h"

class StartupLog {
 public:
  explicit StartupLog(SettingsStore& store) : store_(store) {}

  // Reads how the previous start-up ended, then starts this one's record.
  void begin(const char* version);
  // This start-up has reached stage (a short name). Written to flash at once.
  void mark(const char* stage);
  // This start-up has run long enough to count as finished.
  void finish();

  // "" if the previous start-up finished; otherwise e.g. "0.12.1 stopped at Matter starting".
  const std::string& previousProblem() const { return previousProblem_; }

 private:
  void write(const char* stage);

  SettingsStore& store_;
  std::string version_;
  std::string previousProblem_;
  bool finished_ = false;
};
