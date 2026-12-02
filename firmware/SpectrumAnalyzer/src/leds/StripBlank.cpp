#include "StripBlank.h"

#include <Arduino.h>
#include <esp_heap_caps.h>

#include "../util/Log.h"

namespace {
// RMT ticks of 100 ns (10 MHz). A WS2812B/SK6812 "0" bit: high 300 ns, low 900 ns
// (both parts' datasheets accept this). Black is all "0" bits.
constexpr uint32_t kTickHz = 10000000;
constexpr uint32_t kZeroHighTicks = 3;
constexpr uint32_t kZeroLowTicks = 9;
// Low for 500 us before and after: the strip treats >280 us low as "frame over".
constexpr uint32_t kLatchTicks = 5000;
constexpr uint32_t kTimeoutMillis = 100;   // 150 LEDs take about 5 ms
// A few LEDs' worth of zeros more than the strip has: an LED only takes new data
// once it has all 24 bits, so a frame even a bit short left the last LED lit
// (seen twice in 0.10.5). Bits beyond the last LED fall off the end.
constexpr int kExtraLeds = 8;
}  // namespace

bool blankStrip(int pin, int ledCount) {
  const size_t bits = static_cast<size_t>(ledCount + kExtraLeds) * 24;
  const size_t symbols = bits + 2;   // latch, the bits, latch
  // About 15 KB for 150 LEDs, freed straight away; internal RAM is plentiful this early.
  auto* data = static_cast<rmt_data_t*>(
      heap_caps_malloc(symbols * sizeof(rmt_data_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
  if (data == nullptr) {
    LOG_WARN("leds", "no memory to blank the strip");
    return false;
  }
  rmt_data_t latch;
  latch.level0 = 0;
  latch.duration0 = kLatchTicks;
  latch.level1 = 0;
  latch.duration1 = 1;
  rmt_data_t zero;
  zero.level0 = 1;
  zero.duration0 = kZeroHighTicks;
  zero.level1 = 0;
  zero.duration1 = kZeroLowTicks;
  data[0] = latch;
  for (size_t i = 1; i <= bits; ++i) data[i] = zero;
  data[symbols - 1] = latch;

  // 4 memory blocks (192 symbols, all of the S3's TX memory; free this early)
  // instead of 1: a deeper buffer, so the refill interrupt can't fall behind.
  bool ok = rmtInit(pin, RMT_TX_MODE, RMT_MEM_NUM_BLOCKS_4, kTickHz);
  if (ok) {
    ok = rmtWrite(pin, data, symbols, kTimeoutMillis);
    rmtDeinit(pin);   // FastLED takes the pin when the lights start
  }
  heap_caps_free(data);
  if (!ok) LOG_WARN("leds", "couldn't send the all-dark frame on GPIO %d", pin);
  return ok;
}
