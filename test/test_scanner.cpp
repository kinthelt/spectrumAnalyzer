// Unit tests for the Larson scanner, the rainbow's colour shift and speed, the
// version 2 settings format (and reading version 1), and the web API's new fields.

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <vector>

#include "FakeSettingsStore.h"
#include "TestFramework.h"
#include "modes/ModeManager.h"
#include "settings/SettingsCodec.h"
#include "settings/SettingsManager.h"
#include "web/WebApi.h"

namespace {

constexpr int kN = config::kMaxLedCount;

class Args : public FormArgs {
 public:
  Args(std::initializer_list<std::pair<const std::string, std::string>> v) : values_(v) {}
  const char* get(const char* name) const override {
    auto it = values_.find(name);
    return it == values_.end() ? nullptr : it->second.c_str();
  }

 private:
  std::map<std::string, std::string> values_;
};

LightSettings scanner(ScannerMotion motion = ScannerMotion::Bounce, int tenths = 30) {
  LightSettings s;
  s.mode = Mode::Scanner;
  s.colourA = Rgb{255, 0, 0};
  s.scannerMotion = motion;
  s.scannerTenths = static_cast<uint8_t>(tenths);
  return s;
}

// The middle of the brightest LEDs (the eye is several LEDs at full).
int brightest(const Rgb* out, int n) {
  auto sum = [](const Rgb& c) { return c.r + c.g + c.b; };
  int top = 0;
  for (int i = 0; i < n; ++i) top = std::max(top, sum(out[i]));
  int first = -1, last = -1;
  for (int i = 0; i < n; ++i) {
    if (sum(out[i]) == top) {
      if (first < 0) first = i;
      last = i;
    }
  }
  return (first + last) / 2;
}

int litCount(const Rgb* out, int n, uint8_t atLeast) {
  int lit = 0;
  for (int i = 0; i < n; ++i) lit += out[i].r >= atLeast;
  return lit;
}

float hueOf(const Rgb& c) {
  // Inverse of hueToRgb for fully saturated colours, 0..1.
  const float r = c.r / 255.0f, g = c.g / 255.0f, b = c.b / 255.0f;
  const float mx = std::max({r, g, b}), mn = std::min({r, g, b}), d = mx - mn;
  if (d <= 0) return 0;
  float h;
  if (mx == r) h = std::fmod((g - b) / d + 6.0f, 6.0f);
  else if (mx == g) h = (b - r) / d + 2.0f;
  else h = (r - g) / d + 4.0f;
  return h / 6.0f;
}

// Where in the rainbow's cycle (0..1) a rainbow colour comes: the inverse of
// rainbowRgb, found by searching evenHue, which only moves forward.
float phaseOf(const Rgb& c) {
  const float hue = hueOf(c);
  float lo = 0.0f, hi = 1.0f;
  for (int i = 0; i < 30; ++i) {
    const float mid = (lo + hi) / 2;
    (evenHue(mid) < hue ? lo : hi) = mid;
  }
  return lo;
}

float hueDistance(float a, float b) {
  float d = std::fabs(a - b);
  return d > 0.5f ? 1.0f - d : d;
}

}  // namespace

// ---- Scanner ---------------------------------------------------------------------------------

TEST(scanner_eye_goes_end_to_end_and_back_in_the_set_time) {
  for (ScannerMotion motion : {ScannerMotion::Bounce, ScannerMotion::Swing}) {
    ModeManager m;
    Rgb out[kN];
    const LightSettings s = scanner(motion, 30);   // 3 s per sweep
    uint32_t t = 0;
    for (; t <= 100; t += 10) m.render(s, nullptr, t, out, kN);
    CHECK(brightest(out, kN) <= 6);                  // starts at the bass end (0.1 s in: ~5 LEDs along)
    for (; t <= 3010; t += 10) m.render(s, nullptr, t, out, kN);
    CHECK(brightest(out, kN) >= kN - 4);             // after 3 s: at the far end
    for (; t <= 6010; t += 10) m.render(s, nullptr, t, out, kN);
    CHECK(brightest(out, kN) <= 3);                  // after 6 s: back again
  }
}

TEST(scanner_bounce_is_steady_swing_slows_at_the_ends) {
  // Bounce: a quarter of the sweep time covers a quarter of the strip.
  CHECK(std::fabs(ScannerMode::eyePosition(ScannerMotion::Bounce, 0.25f, 101) - 25.0f) < 0.01f);
  CHECK(std::fabs(ScannerMode::eyePosition(ScannerMotion::Bounce, 1.5f, 101) - 50.0f) < 0.01f);
  // Swing: same ends and middle, but slow near the ends.
  CHECK(std::fabs(ScannerMode::eyePosition(ScannerMotion::Swing, 0.5f, 101) - 50.0f) < 0.01f);
  CHECK(ScannerMode::eyePosition(ScannerMotion::Swing, 0.1f, 101) < 3.0f);   // Bounce: 10
  CHECK(std::fabs(ScannerMode::eyePosition(ScannerMotion::Swing, 1.0f, 101) - 100.0f) < 0.01f);
  CHECK(ScannerMode::eyePosition(ScannerMotion::Swing, 0.3f, 1) == 0.0f);    // one LED
}

TEST(scanner_eye_and_tail) {
  ModeManager m;
  Rgb out[kN];
  const LightSettings s = scanner(ScannerMotion::Bounce, 60);   // 6 s per sweep: ~25 LEDs/s
  for (uint32_t t = 0; t <= 3000; t += 10) m.render(s, nullptr, t, out, kN);
  const int eye = brightest(out, kN);   // halfway, moving towards the far end
  CHECK(eye > 60 && eye < 90);
  const int full = litCount(out, kN, 250);
  CHECK(full >= 4 && full <= 6);                        // eye about 5 LEDs wide
  for (int i = eye + 4; i < kN; ++i) CHECK(out[i].r == 0);   // nothing ahead of it
  CHECK(out[eye - 8].r > 10);                           // a tail behind it...
  CHECK(out[eye - 8].r > out[eye - 16].r);              // ...fading with distance
  CHECK(out[eye - 30].r < 5);                           // gone after ~20 LEDs
}

TEST(scanner_uses_colour_a) {
  ModeManager m;
  Rgb out[kN];
  LightSettings s = scanner();
  s.colourA = Rgb{0, 120, 255};
  for (uint32_t t = 0; t <= 500; t += 10) m.render(s, nullptr, t, out, kN);
  CHECK(out[brightest(out, kN)] == (Rgb{0, 120, 255}));
}

TEST(scanner_following_music_dims_in_silence_and_follows_loudness) {
  ModeManager m;
  Rgb out[kN];
  LightSettings s = scanner();
  s.scannerFollowsMusic = true;
  AudioFrame quiet;
  quiet.silent = true;
  uint32_t t = 0;
  for (; t <= 2000; t += 10) m.render(s, &quiet, t, out, kN);
  const int q = out[brightest(out, kN)].r;
  CHECK(q >= 60 && q <= 68);                     // a quarter of 255, still moving
  AudioFrame loud;
  loud.silent = false;
  for (int i = 0; i < kN; ++i) loud.level[i] = 0.6f;
  for (; t <= 2300; t += 10) m.render(s, &loud, t, out, kN);
  CHECK(out[brightest(out, kN)].r >= 250);       // loud music: full
  AudioFrame mid;
  mid.silent = false;
  for (int i = 0; i < kN; ++i) mid.level[i] = 0.25f;   // half of "full" (0.5)
  for (; t <= 4300; t += 10) m.render(s, &mid, t, out, kN);
  const int h = out[brightest(out, kN)].r;
  CHECK(h > 150 && h < 175);                     // 0.25 + 0.75 * 0.5 = 0.625 of 255
  s.scannerFollowsMusic = false;
  m.render(s, &quiet, t + 10, out, kN);
  CHECK(out[brightest(out, kN)].r >= 250);       // off: always full
}

TEST(scanner_short_strips) {
  for (int n : {1, 2, 7}) {
    ModeManager m;
    std::vector<Rgb> out(n);
    for (uint32_t t = 0; t <= 5000; t += 10) m.render(scanner(), nullptr, t, out.data(), n);
    CHECK(out[brightest(out.data(), n)].r > 0);
  }
}

// ---- Rainbow ---------------------------------------------------------------------------------

TEST(rainbow_speed_setting) {
  ModeManager m;
  Rgb out[kN];
  LightSettings s;
  s.mode = Mode::Rainbow;
  s.rainbowSeconds = 30;
  m.render(s, nullptr, 0, out, kN);
  m.render(s, nullptr, 10000, out, kN);   // a third of 30 s
  CHECK(std::fabs(phaseOf(out[0]) - 1.0f / 3) < 0.005f);
}

TEST(rainbow_speed_change_never_jumps) {
  ModeManager m;
  Rgb out[kN];
  LightSettings s;
  s.mode = Mode::Rainbow;
  s.rainbowSeconds = 60;
  m.render(s, nullptr, 0, out, kN);
  m.render(s, nullptr, 7000, out, kN);
  const float before = phaseOf(out[0]);
  s.rainbowSeconds = 5;   // much faster from here on
  m.render(s, nullptr, 7010, out, kN);
  CHECK(hueDistance(phaseOf(out[0]), before) < 0.01f);   // 10 ms at the new pace: barely moved
}

TEST(rainbow_sweep_spreads_a_quarter_and_moves_bass_to_treble) {
  ModeManager m;
  Rgb out[kN];
  LightSettings s;
  s.mode = Mode::Rainbow;
  s.rainbowShift = RainbowShift::Sweep;
  s.rainbowSeconds = 60;
  m.render(s, nullptr, 0, out, kN);
  CHECK(hueDistance(phaseOf(out[0]), phaseOf(out[kN - 1])) > 0.24f &&
        hueDistance(phaseOf(out[0]), phaseOf(out[kN - 1])) < 0.26f);   // a quarter of the wheel
  const float bassHue = phaseOf(out[0]);
  // A colour travels towards the treble end: the bass end's colour now is found
  // further along a few seconds later.
  m.render(s, nullptr, 3000, out, kN);   // 1/20 of the wheel: 1/5 of the strip
  const int expected = (kN - 1) / 5;
  CHECK(hueDistance(phaseOf(out[expected]), bassHue) < 0.01f);
}

TEST(spectrum_rainbow_follows_shift_and_speed) {
  ModeManager m;
  Rgb out[kN];
  AudioFrame audio;
  audio.silent = false;
  for (int i = 0; i < kN; ++i) audio.level[i] = 1.0f;
  LightSettings s;
  s.mode = Mode::SpectrumSmooth;
  s.spectrumColour = SpectrumColour::RainbowCycle;
  s.rainbowShift = RainbowShift::Sweep;
  for (uint32_t t = 0; t <= 2000; t += 10) m.render(s, &audio, t, out, kN);
  CHECK(hueDistance(phaseOf(out[0]), phaseOf(out[kN - 1])) > 0.2f);   // sweeping, not one colour
  s.rainbowShift = RainbowShift::AllAtOnce;
  m.render(s, &audio, 2010, out, kN);
  CHECK(hueDistance(phaseOf(out[0]), phaseOf(out[kN - 1])) < 0.01f);
}

// ---- Settings format ---------------------------------------------------------------------------

TEST(codec_version_2_round_trips_the_new_settings) {
  LightSettings s;
  s.mode = Mode::Scanner;
  s.rainbowShift = RainbowShift::Sweep;
  s.rainbowSeconds = 287;
  s.scannerTenths = 45;
  s.scannerMotion = ScannerMotion::Bounce;
  s.scannerFollowsMusic = true;
  uint8_t buf[settings_codec::kEncodedSize];
  settings_codec::encode(s, buf);
  LightSettings back;
  CHECK(settings_codec::decode(buf, sizeof(buf), &back));
  CHECK(back == s);
}

TEST(codec_reads_version_1_with_todays_behaviour) {
  // A preset saved by firmware 0.10.x: Gradient, rainbow spectrum colour.
  const uint8_t v1[settings_codec::kVersion1Size] = {1, 3, 0, 1, 80, 255, 0, 0, 0, 47, 255};
  LightSettings s;
  CHECK(settings_codec::decode(v1, sizeof(v1), &s));
  CHECK(s.mode == Mode::Gradient && s.brightness == 80 && s.colourB == (Rgb{0, 47, 255}));
  CHECK(s.rainbowShift == RainbowShift::AllAtOnce);
  CHECK_EQ(s.rainbowSeconds, 60);
  CHECK_EQ(s.scannerTenths, 30);
  CHECK(s.scannerMotion == ScannerMotion::Swing && !s.scannerFollowsMusic);
}

TEST(codec_presets_saved_by_old_firmware_still_load) {
  FakeSettingsStore store;
  const uint8_t v1[settings_codec::kVersion1Size] = {1, 4, 0, 1, 51, 255, 0, 0, 0, 47, 255};
  store.write("p2", v1, sizeof(v1));
  store.write("cur", v1, sizeof(v1));
  SettingsManager m(store);
  m.begin();
  CHECK(m.presetUsed(2) && m.preset(2)->mode == Mode::Rainbow);
  CHECK(m.current().mode == Mode::Rainbow && m.current().rainbowSeconds == 60);
}

TEST(codec_rejects_bad_new_values) {
  uint8_t buf[settings_codec::kEncodedSize];
  LightSettings s, out;
  for (int field : {11, 12, 14, 15, 16}) {
    settings_codec::encode(s, buf);
    if (field == 12) {
      buf[12] = 4;   // 4 s: under the 5 s minimum
      buf[13] = 0;
    } else {
      buf[field] = 200;
    }
    if (settings_codec::decode(buf, sizeof(buf), &out)) std::printf("      accepted bad byte %d\n", field);
    CHECK(!settings_codec::decode(buf, sizeof(buf), &out));
  }
  settings_codec::encode(s, buf);
  buf[1] = kModeCount;   // a mode from a future firmware
  CHECK(!settings_codec::decode(buf, sizeof(buf), &out));
}

// ---- Web API ------------------------------------------------------------------------------------

TEST(web_new_fields_and_their_limits) {
  FakeSettingsStore store;
  SettingsManager settings(store);
  settings.begin();
  CHECK(web_api::applyState(Args{{"mode", "scanner"}, {"scannerTenths", "45"}, {"scannerMotion", "bounce"},
                                 {"scannerMusic", "1"}, {"rainbowShift", "sweep"}, {"rainbowSeconds", "300"}},
                            settings, 0) == "");
  const LightSettings& s = settings.current();
  CHECK(s.mode == Mode::Scanner && s.scannerTenths == 45 && s.scannerMotion == ScannerMotion::Bounce);
  CHECK(s.scannerFollowsMusic && s.rainbowShift == RainbowShift::Sweep && s.rainbowSeconds == 300);

  const LightSettings before = settings.current();
  for (const auto& bad : std::vector<std::pair<std::string, std::string>>{
           {"scannerTenths", "9"}, {"scannerTenths", "101"}, {"scannerMotion", "spin"}, {"scannerMusic", "yes"},
           {"rainbowShift", "wave"}, {"rainbowSeconds", "4"}, {"rainbowSeconds", "301"}, {"rainbowSeconds", "1.5"}}) {
    const std::string err = web_api::applyState(Args{{"on", "0"}, bad}, settings, 0);
    if (err.empty()) std::printf("      accepted bad %s=%s\n", bad.first.c_str(), bad.second.c_str());
    CHECK(!err.empty());
    CHECK(settings.current() == before);   // all or nothing
  }
  const std::string json = web_api::stateJson(settings, DeviceStatus{});
  for (const char* field : {"\"rainbowShift\":\"sweep\"", "\"rainbowSeconds\":300", "\"scannerTenths\":45",
                            "\"scannerMotion\":\"bounce\"", "\"scannerMusic\":true", "\"scanner\"]"}) {
    if (json.find(field) == std::string::npos) std::printf("      missing: %s\n", field);
    CHECK(json.find(field) != std::string::npos);
  }
}

TEST(presets_keep_the_new_settings) {
  FakeSettingsStore store;
  SettingsManager settings(store);
  settings.begin();
  web_api::applyState(Args{{"mode", "scanner"}, {"scannerTenths", "70"}, {"scannerMusic", "1"}}, settings, 0);
  settings.savePreset(0, "Scanner");
  web_api::applyState(Args{{"mode", "solid"}, {"scannerTenths", "20"}, {"scannerMusic", "0"}}, settings, 0);
  settings.recallPreset(0, 0);
  CHECK(settings.current().mode == Mode::Scanner && settings.current().scannerTenths == 70);
  CHECK(settings.current().scannerFollowsMusic);
}
