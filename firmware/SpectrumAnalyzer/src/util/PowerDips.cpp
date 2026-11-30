#include "PowerDips.h"

void PowerDips::begin(bool thisStartWasDip) {
  uint8_t b[4] = {};
  count_ = store_.read(kKey, b, sizeof(b)) == sizeof(b)
               ? static_cast<uint32_t>(b[0] | (b[1] << 8) | (b[2] << 16) | (static_cast<uint32_t>(b[3]) << 24))
               : 0;
  thisStart_ = thisStartWasDip;
  if (!thisStartWasDip) return;
  if (count_ < UINT32_MAX) ++count_;
  b[0] = static_cast<uint8_t>(count_);
  b[1] = static_cast<uint8_t>(count_ >> 8);
  b[2] = static_cast<uint8_t>(count_ >> 16);
  b[3] = static_cast<uint8_t>(count_ >> 24);
  store_.write(kKey, b, sizeof(b));
}
