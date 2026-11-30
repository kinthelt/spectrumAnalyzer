#include "StartupLog.h"

#include <cstring>

namespace {
constexpr const char* kKey = "boot";
constexpr const char* kDone = "done";
constexpr size_t kMaxRecord = 64;   // "version|stage"
}  // namespace

void StartupLog::begin(const char* version) {
  version_ = version;
  previousProblem_.clear();
  finished_ = false;
  uint8_t buf[kMaxRecord];
  const size_t n = store_.read(kKey, buf, sizeof(buf));
  if (n > 0) {
    const std::string record(reinterpret_cast<const char*>(buf), n);
    const size_t bar = record.find('|');
    if (bar != std::string::npos && record.compare(bar + 1, std::string::npos, kDone) != 0) {
      previousProblem_ = record.substr(0, bar) + " stopped at " + record.substr(bar + 1);
    }
  }
  write("start");
}

void StartupLog::mark(const char* stage) {
  if (!finished_) write(stage);
}

void StartupLog::finish() {
  if (finished_) return;
  write(kDone);
  finished_ = true;
}

void StartupLog::write(const char* stage) {
  std::string record = version_ + "|" + stage;
  if (record.size() > kMaxRecord) record.resize(kMaxRecord);
  store_.write(kKey, reinterpret_cast<const uint8_t*>(record.data()), record.size());
}
