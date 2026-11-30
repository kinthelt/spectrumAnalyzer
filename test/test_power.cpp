// Unit tests for the 0.10.5 power-dip fixes: the soft start and the power-dip counter.

#include <string>

#include "FakeSettingsStore.h"
#include "TestFramework.h"
#include "leds/SoftStart.h"
#include "util/PowerDips.h"
#include "web/WebApi.h"

TEST(soft_start_fades_up_when_the_lights_start) {
  SoftStart s(2000);
  CHECK_EQ(s.apply(200, true, 5000), 0);      // first frame: dark
  CHECK_EQ(s.apply(200, true, 5500), 50);     // a quarter of the way
  CHECK_EQ(s.apply(200, true, 6000), 100);
  CHECK_EQ(s.apply(200, true, 6999), 199);
  CHECK_EQ(s.apply(200, true, 7000), 200);    // done
  CHECK_EQ(s.apply(200, true, 60000), 200);
}

TEST(soft_start_rises_in_small_steps) {
  // At 100 frames a second, no frame jumps more than a couple of brightness steps.
  SoftStart s(2000);
  int last = s.apply(255, true, 0), biggest = 0;
  for (uint32_t t = 10; t <= 2100; t += 10) {
    const int b = s.apply(255, true, t);
    CHECK(b >= last);
    if (b - last > biggest) biggest = b - last;
    last = b;
  }
  CHECK_EQ(last, 255);
  CHECK(biggest <= 2);
}

TEST(soft_start_again_when_switched_on) {
  SoftStart s(2000);
  s.apply(128, true, 0);
  CHECK_EQ(s.apply(128, true, 3000), 128);
  s.apply(128, false, 4000);                  // off (the mode draws black)
  CHECK_EQ(s.apply(128, true, 5000), 0);      // on again: from dark
  CHECK_EQ(s.apply(128, true, 6000), 64);
  CHECK_EQ(s.apply(128, true, 7000), 128);
}

TEST(soft_start_starting_off_fades_in_at_switch_on) {
  SoftStart s(2000);
  s.apply(128, false, 0);
  s.apply(128, false, 10000);
  CHECK_EQ(s.apply(128, true, 20000), 0);
  CHECK_EQ(s.apply(128, true, 22000), 128);
}

TEST(soft_start_leaves_brightness_changes_alone_while_on) {
  SoftStart s(2000);
  s.apply(20, true, 0);
  CHECK_EQ(s.apply(20, true, 3000), 20);
  CHECK_EQ(s.apply(255, true, 3010), 255);    // the slider or Home: at once
  CHECK_EQ(s.apply(10, true, 3020), 10);
}

TEST(soft_start_survives_the_millis_wrap) {
  SoftStart s(2000);
  s.apply(100, true, 0xFFFFFC18u);            // 1 s before millis() wraps
  CHECK_EQ(s.apply(100, true, 0xFFFFFFFFu), 49);
  CHECK_EQ(s.apply(100, true, 1000), 100);
}

TEST(power_dips_counts_only_brownout_starts) {
  FakeSettingsStore store;
  {
    PowerDips d(store);
    d.begin(false);
    CHECK_EQ(d.count(), 0u);
    CHECK(!d.thisStartWasDip());
  }
  CHECK_EQ(store.writes, 0);   // no flash writes for ordinary starts
  {
    PowerDips d(store);
    d.begin(true);
    CHECK_EQ(d.count(), 1u);
    CHECK(d.thisStartWasDip());
  }
  {
    PowerDips d(store);
    d.begin(true);
    CHECK_EQ(d.count(), 2u);
  }
  PowerDips d(store);
  d.begin(false);
  CHECK_EQ(d.count(), 2u);     // kept across ordinary starts
  CHECK(!d.thisStartWasDip());
}

TEST(power_dips_counts_past_255) {
  FakeSettingsStore store;
  const uint8_t b[4] = {0xFF, 0x01, 0, 0};   // 511
  store.write("dips", b, sizeof(b));
  PowerDips d(store);
  d.begin(true);
  CHECK_EQ(d.count(), 512u);
}

TEST(power_dips_ignores_a_damaged_record) {
  FakeSettingsStore store;
  const uint8_t b[2] = {7, 7};
  store.write("dips", b, sizeof(b));
  PowerDips d(store);
  d.begin(false);
  CHECK_EQ(d.count(), 0u);
}

TEST(power_dips_shown_on_the_web_page) {
  FakeSettingsStore store;
  SettingsManager settings(store);
  settings.begin();
  DeviceStatus st;
  st.powerDips = 3;
  st.powerDipThisStart = true;
  const std::string json = web_api::stateJson(settings, st);
  CHECK(json.find("\"powerDips\":{\"count\":3,\"thisStart\":true}") != std::string::npos);
}
