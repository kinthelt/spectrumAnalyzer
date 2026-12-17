// Unit tests for colour correction: the model, keeping it in flash, and the web API.

#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "FakeSettingsStore.h"
#include "TestFramework.h"
#include "settings/ColourCorrectionManager.h"
#include "settings/SettingsManager.h"
#include "web/WebApi.h"

namespace {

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

ColourCorrection cc(int r, int g, int b) {
  ColourCorrection c;
  c.red = static_cast<uint8_t>(r);
  c.green = static_cast<uint8_t>(g);
  c.blue = static_cast<uint8_t>(b);
  return c;
}

}  // namespace

// ---- The model ------------------------------------------------------------------------------

TEST(colour_correction_defaults_to_none) {
  const ColourCorrection c;
  CHECK(c.none());
  CHECK(colour_correction::validate(c).empty());
  for (int v : {0, 1, 127, 128, 254, 255}) {
    const Rgb in{static_cast<uint8_t>(v), static_cast<uint8_t>(255 - v), static_cast<uint8_t>(v / 2)};
    CHECK(colour_correction::apply(c, in) == in);   // 100% leaves every value exactly as it was
  }
}

TEST(colour_correction_scales_each_channel_on_its_own) {
  const ColourCorrection c = cc(100, 60, 20);
  CHECK(!c.none());
  CHECK(colour_correction::apply(c, Rgb{255, 255, 255}) == (Rgb{255, 153, 51}));
  CHECK(colour_correction::apply(c, Rgb{200, 0, 0}) == (Rgb{200, 0, 0}));     // red untouched
  CHECK(colour_correction::apply(c, Rgb{0, 100, 10}) == (Rgb{0, 60, 2}));      // rounded to nearest
  CHECK(colour_correction::apply(c, Rgb{0, 0, 0}) == (Rgb{0, 0, 0}));
  // Never brighter than the input, so the power limit is never exceeded.
  for (int v = 0; v < 256; ++v) {
    const Rgb in{static_cast<uint8_t>(v), static_cast<uint8_t>(v), static_cast<uint8_t>(v)};
    const Rgb out = colour_correction::apply(cc(20, 57, 99), in);
    CHECK(out.r <= in.r && out.g <= in.g && out.b <= in.b);
  }
}

TEST(colour_correction_limits) {
  CHECK(colour_correction::validate(cc(20, 20, 20)).empty());
  CHECK(colour_correction::validate(cc(100, 100, 100)).empty());
  CHECK(!colour_correction::validate(cc(19, 100, 100)).empty());
  CHECK(!colour_correction::validate(cc(100, 101, 100)).empty());
  CHECK(!colour_correction::validate(cc(100, 100, 0)).empty());
}

TEST(colour_correction_flash_format_round_trips_and_rejects_junk) {
  uint8_t buf[colour_correction::kEncodedSize];
  colour_correction::encode(cc(90, 65, 40), buf);
  ColourCorrection back;
  CHECK(colour_correction::decode(buf, sizeof(buf), &back));
  CHECK(back == cc(90, 65, 40));

  const ColourCorrection untouched = cc(50, 50, 50);
  ColourCorrection out = untouched;
  const uint8_t badVersion[] = {2, 90, 65, 40};
  const uint8_t outOfRange[] = {1, 90, 10, 40};
  const uint8_t tooLong[] = {1, 90, 65, 40, 0};
  CHECK(!colour_correction::decode(badVersion, sizeof(badVersion), &out));
  CHECK(!colour_correction::decode(outOfRange, sizeof(outOfRange), &out));
  CHECK(!colour_correction::decode(tooLong, sizeof(tooLong), &out));
  CHECK(!colour_correction::decode(buf, 0, &out));
  CHECK(out == untouched);
}

// ---- Keeping it in flash ----------------------------------------------------------------------

TEST(colour_correction_starts_as_none_without_a_saved_one) {
  FakeSettingsStore store;
  ColourCorrectionManager m(store);
  m.begin();
  CHECK(m.current().none());
  store.data["colour"] = {1, 5, 5, 5};   // unreadable: ignored
  m.begin();
  CHECK(m.current().none());
}

TEST(colour_correction_applies_at_once_and_saves_after_the_delay) {
  FakeSettingsStore store;
  ColourCorrectionManager m(store);
  m.begin();
  // Dragging a slider: many changes, applied at once, one write at the end.
  for (uint32_t t = 0, g = 100; g >= 60; t += 100, g -= 5) {
    CHECK(m.change(cc(100, static_cast<int>(g), 100), t).empty());
    CHECK(m.current().green == g);
    m.tick(t);
  }
  CHECK(m.hasUnsavedChanges());
  CHECK_EQ(store.writes, 0);
  m.tick(800 + ColourCorrectionManager::kSaveDelayMillis - 1);
  CHECK_EQ(store.writes, 0);
  m.tick(800 + ColourCorrectionManager::kSaveDelayMillis);
  CHECK_EQ(store.writes, 1);
  CHECK(!m.hasUnsavedChanges());

  ColourCorrectionManager after(store);
  after.begin();
  CHECK(after.current() == cc(100, 60, 100));
}

TEST(colour_correction_back_to_what_was_saved_needs_no_write) {
  FakeSettingsStore store;
  ColourCorrectionManager m(store);
  m.begin();
  m.change(cc(100, 80, 100), 0);
  m.change(cc(100, 100, 100), 100);
  CHECK(!m.hasUnsavedChanges());
  m.tick(100000);
  CHECK_EQ(store.writes, 0);
}

TEST(colour_correction_refuses_bad_values) {
  FakeSettingsStore store;
  ColourCorrectionManager m(store);
  m.begin();
  m.change(cc(90, 90, 90), 0);
  CHECK(!m.change(cc(90, 10, 90), 10).empty());
  CHECK(m.current() == cc(90, 90, 90));
}

TEST(colour_correction_failed_write_is_retried_and_flush_saves_now) {
  FakeSettingsStore store;
  ColourCorrectionManager m(store);
  m.begin();
  m.change(cc(70, 100, 100), 0);
  store.failWrites = true;
  m.tick(ColourCorrectionManager::kSaveDelayMillis);
  CHECK_EQ(store.writes, 1);
  CHECK(m.hasUnsavedChanges());
  m.tick(ColourCorrectionManager::kSaveDelayMillis + 10);   // not hammered
  CHECK_EQ(store.writes, 1);
  store.failWrites = false;
  m.tick(2 * ColourCorrectionManager::kSaveDelayMillis);
  CHECK_EQ(store.writes, 2);
  CHECK(!m.hasUnsavedChanges());

  m.change(cc(70, 50, 100), 0);
  m.flush();   // just before a restart
  CHECK(!m.hasUnsavedChanges());
  ColourCorrectionManager after(store);
  after.begin();
  CHECK(after.current() == cc(70, 50, 100));
}

TEST(colour_correction_survives_reset_settings) {
  FakeSettingsStore store;
  SettingsManager settings(store);
  settings.begin();
  ColourCorrectionManager m(store);
  m.begin();
  m.change(cc(100, 70, 85), 0);
  m.flush();
  settings.factoryReset();
  ColourCorrectionManager after(store);
  after.begin();
  CHECK(after.current() == cc(100, 70, 85));   // kept, like the strip setup
}

// ---- Web API ---------------------------------------------------------------------------------

TEST(colour_correction_web_api) {
  FakeSettingsStore store;
  ColourCorrectionManager m(store);
  m.begin();
  CHECK(web_api::applyColourCorrection(Args{{"green", "65"}}, m, 0).empty());
  CHECK(m.current() == cc(100, 65, 100));   // only the field sent
  CHECK(web_api::applyColourCorrection(Args{{"red", "90"}, {"blue", "20"}}, m, 0).empty());
  CHECK(m.current() == cc(90, 65, 20));
  const ColourCorrection before = m.current();
  for (const auto& bad : std::vector<std::pair<std::string, std::string>>{
           {"red", "19"}, {"green", "101"}, {"blue", "0"}, {"red", "5a"}, {"green", ""}, {"blue", "-50"}}) {
    // Each bad field with a valid one alongside: nothing at all changes.
    const std::string err = web_api::applyColourCorrection(
        Args{{bad.first, bad.second}, {bad.first == "red" ? "green" : "red", "50"}}, m, 0);
    if (err.empty()) std::printf("      accepted bad %s=%s\n", bad.first.c_str(), bad.second.c_str());
    CHECK(!err.empty());
    CHECK(m.current() == before);
  }
}

TEST(colour_correction_state_json) {
  FakeSettingsStore store;
  SettingsManager settings(store);
  settings.begin();
  DeviceStatus st;
  st.hostname = "spectrum";
  st.colourCorrection = cc(100, 70, 85);
  const std::string json = web_api::stateJson(settings, st);
  std::ofstream("build/json/state_colour.json") << json;
  const char* field = "\"colourCorrection\":{\"red\":100,\"green\":70,\"blue\":85,\"min\":20,\"max\":100}";
  if (json.find(field) == std::string::npos) std::printf("      missing: %s\n", field);
  CHECK(json.find(field) != std::string::npos);
}
