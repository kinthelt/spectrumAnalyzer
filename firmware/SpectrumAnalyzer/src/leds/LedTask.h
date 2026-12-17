// The LED task: its own FreeRTOS task on core 1, above the Arduino loop's
// priority, drawing one frame every 10 ms on a fixed beat.
//
// It owns everything LED-side: taking audio frames, the modes, FastLED, and the
// frame statistics. It reads settings only through a shared snapshot that the
// Arduino loop publishes, so network work in the loop (web page, Wi-Fi setup)
// can never delay a frame, and the two never touch the same data unguarded.
// During a firmware update it shows the update colours instead of the mode
// (see modes/UpdateBar.h). Colour correction applies to what the modes draw,
// not to the update colours.
#pragma once

#include <atomic>

#include "../audio/AudioInput.h"
#include "../config/Config.h"
#include "../diag/FrameStats.h"
#include "../modes/ModeManager.h"
#include "../settings/ColourCorrection.h"
#include "../settings/LightSettings.h"
#include "../update/UpdateProgress.h"
#include "../util/Shared.h"
#include "LedOutput.h"
#include "SoftStart.h"

class LedTask {
 public:
  LedTask(AudioInput& audio, const Shared<LightSettings>& settings,
          const Shared<UpdateProgress>& update)
      : audio_(audio), settings_(settings), update_(update) {}

  // Sets up FastLED for count LEDs and starts the task. Call once from setup(),
  // after the first settings snapshot has been published.
  void start(int count);

  // Bytes of the task's stack never used so far (0 before start). For sizing the stack.
  uint32_t stackSpareBytes() const { return task_ != nullptr ? uxTaskGetStackHighWaterMark(task_) : 0; }

  // Bass end on the right: mirrors the whole picture. Safe from any task.
  void setMirrored(bool mirrored) { leds_.setMirrored(mirrored); }

  // Colour correction for the modes' colours. Safe from any task; applies from the next frame.
  void setCorrection(const ColourCorrection& c) {
    correction_.store(static_cast<uint32_t>(c.red) | static_cast<uint32_t>(c.green) << 8 |
                      static_cast<uint32_t>(c.blue) << 16);
  }

 private:
  static void entry(void* self);
  void run();
  void drawFrame(uint32_t nowMillis);

  AudioInput& audio_;
  const Shared<LightSettings>& settings_;
  const Shared<UpdateProgress>& update_;

  TaskHandle_t task_ = nullptr;
  LedOutput leds_;
  ModeManager modes_;
  FrameStats stats_{config::kStatsIntervalMillis};

  LightSettings current_;
  unsigned settingsVersion_ = 0;
  UpdateProgress updateProgress_;
  unsigned updateVersion_ = 0;
  bool showingUpdate_ = false;
  SoftStart softStart_{config::kSoftStartMillis};
  uint8_t appliedBrightness_ = 0;   // last brightness given to FastLED
  int heldFrames_ = 0;   // frames sent since the strip started holding the update colour
  AudioFrame audioFrame_;
  bool haveAudio_ = false;
  uint32_t lastAudioMillis_ = 0;
  Rgb frame_[config::kMaxLedCount];       // as the modes drew it
  Rgb corrected_[config::kMaxLedCount];   // with colour correction, as sent
  std::atomic<uint32_t> correction_{100u | 100u << 8 | 100u << 16};   // red | green << 8 | blue << 16
  int count_ = config::kMaxLedCount;   // LEDs in use
};
