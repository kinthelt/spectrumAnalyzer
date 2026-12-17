#include "ColourCorrectionManager.h"

namespace {
constexpr const char* kKey = "colour";
}  // namespace

void ColourCorrectionManager::begin() {
  current_ = ColourCorrection{};
  uint8_t buf[colour_correction::kEncodedSize + 1];
  colour_correction::decode(buf, store_.read(kKey, buf, sizeof(buf)), &current_);
  saved_ = current_;
  dirty_ = false;
}

std::string ColourCorrectionManager::change(const ColourCorrection& next, uint32_t nowMillis) {
  const std::string err = colour_correction::validate(next);
  if (!err.empty()) return err;
  current_ = next;
  dirty_ = current_ != saved_;
  lastChangeMillis_ = nowMillis;
  return "";
}

void ColourCorrectionManager::tick(uint32_t nowMillis) {
  if (!dirty_ || nowMillis - lastChangeMillis_ < kSaveDelayMillis) return;
  // A failed write stays pending and is tried again after another delay.
  if (!write()) lastChangeMillis_ = nowMillis;
}

void ColourCorrectionManager::flush() {
  if (dirty_) write();
}

bool ColourCorrectionManager::write() {
  uint8_t buf[colour_correction::kEncodedSize];
  colour_correction::encode(current_, buf);
  if (!store_.write(kKey, buf, sizeof(buf))) return false;
  saved_ = current_;
  dirty_ = false;
  return true;
}
