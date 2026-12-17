#include "LedTask.h"

#include <Arduino.h>

#include "../modes/UpdateBar.h"
#include "../util/Log.h"

void LedTask::start(int count) {
  leds_.begin(count);
  count_ = leds_.count();
  settingsVersion_ = settings_.get(&current_);
  leds_.setBrightness(0);   // the first frames fade up (SoftStart)
  appliedBrightness_ = 0;
  stats_.begin(millis());

  if (xTaskCreatePinnedToCore(entry, "leds", config::kLedTaskStackBytes, this,
                              config::kLedTaskPriority, &task_, config::kLedTaskCore) != pdPASS) {
    LOG_ERROR("leds", "could not start the LED task");
  }
}

void LedTask::entry(void* self) { static_cast<LedTask*>(self)->run(); }

void LedTask::run() {
  // A fixed beat: each frame starts exactly one period after the previous one
  // was due, so small delays elsewhere don't add up (they did when frames were
  // timed from the loop: 93.7 fps instead of 100).
  const TickType_t period = pdMS_TO_TICKS(config::kFrameIntervalMicros / 1000);
  TickType_t lastWake = xTaskGetTickCount();
  for (;;) {
    vTaskDelayUntil(&lastWake, period);
    drawFrame(millis());
  }
}

void LedTask::drawFrame(uint32_t nowMillis) {
  // Newest audio frame from core 0, if one has arrived.
  if (audio_.latest(&audioFrame_)) {
    haveAudio_ = true;
    lastAudioMillis_ = nowMillis;
    stats_.recordAudio(audioFrame_.dspMicros);
  }

  // Settings changed in the loop (console, web page): take a copy.
  if (settings_.version() != settingsVersion_) settingsVersion_ = settings_.get(&current_);

  // Audio that has stopped arriving counts as none (the spectrum modes go dark).
  const bool audioFresh = haveAudio_ && nowMillis - lastAudioMillis_ < config::kAudioStaleMillis;
  modes_.render(current_, audioFresh ? &audioFrame_ : nullptr, nowMillis, frame_, count_);

  // A firmware update in progress replaces the mode's picture, at a brightness
  // that shows even if the lights were off or dimmed.
  if (update_.version() != updateVersion_) updateVersion_ = update_.get(&updateProgress_);
  const bool showUpdate = update_bar::render(updateProgress_, nowMillis, config::kUpdateFailFlashMillis,
                                             frame_, count_);
  showingUpdate_ = showUpdate;
  // The mode's brightness, faded up after the lights start or are switched on.
  // Called every frame so it sees every switch-on, even during an update.
  const uint8_t eased = softStart_.apply(current_.brightness, current_.on, nowMillis);
  const uint8_t brightness = showUpdate ? config::kUpdateBrightness : eased;
  if (brightness != appliedBrightness_) {
    leds_.setBrightness(brightness);
    appliedBrightness_ = brightness;
  }
  // While the file is written to flash, send the steady colour a few times and
  // then leave the strip alone: frames sent during flash writes get garbled.
  if (showUpdate && update_bar::holdsStill(updateProgress_)) {
    if (heldFrames_ >= update_bar::kHoldFrames) return;
    ++heldFrames_;
  } else {
    heldFrames_ = 0;
  }
  // Colour correction for the room; the update colours are sent as they are, so
  // they always mean the same thing.
  const uint32_t packed = correction_.load();
  ColourCorrection correction;
  correction.red = static_cast<uint8_t>(packed);
  correction.green = static_cast<uint8_t>(packed >> 8);
  correction.blue = static_cast<uint8_t>(packed >> 16);
  const Rgb* out = frame_;
  if (!showUpdate && !correction.none()) {
    for (int i = 0; i < count_; ++i) corrected_[i] = colour_correction::apply(correction, frame_[i]);
    out = corrected_;
  }
  leds_.write(out, count_);
  leds_.show();

  stats_.recordFrame(leds_.lastShowMicros());
  stats_.logIfDue(nowMillis);
}
