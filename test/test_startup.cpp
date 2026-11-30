// Unit tests for StartupLog: spotting a start-up that never finished, even after
// an update was rolled back to the previous firmware.

#include <string>

#include "FakeSettingsStore.h"
#include "TestFramework.h"
#include "util/StartupLog.h"
#include "web/WebApi.h"

TEST(startup_log_first_ever_start_has_nothing_to_report) {
  FakeSettingsStore store;
  StartupLog log(store);
  log.begin("0.10.4");
  CHECK(log.previousProblem().empty());
}

TEST(startup_log_finished_start_up_is_quiet_next_time) {
  FakeSettingsStore store;
  {
    StartupLog log(store);
    log.begin("0.10.4");
    log.mark("loop running");
    log.finish();
    log.mark("too late");   // after finishing, nothing more is recorded
  }
  StartupLog next(store);
  next.begin("0.10.4");
  CHECK(next.previousProblem().empty());
}

TEST(startup_log_reports_where_an_update_stopped_after_rollback) {
  FakeSettingsStore store;
  {
    StartupLog failed(store);   // the update: hangs while Matter starts
    failed.begin("0.12.1");
    failed.mark("settings loaded");
    failed.mark("loop running");
    failed.mark("Matter starting");
  }
  StartupLog previous(store);   // the watchdog restarts; the old firmware comes back
  previous.begin("0.10.4");
  CHECK(previous.previousProblem() == "0.12.1 stopped at Matter starting");
  previous.finish();
  StartupLog later(store);      // reported once, not forever
  later.begin("0.10.4");
  CHECK(later.previousProblem().empty());
}

TEST(startup_log_hang_before_any_stage) {
  FakeSettingsStore store;
  {
    StartupLog failed(store);
    failed.begin("0.12.1");
  }
  StartupLog next(store);
  next.begin("0.10.4");
  CHECK(next.previousProblem() == "0.12.1 stopped at start");
}

TEST(startup_log_shown_on_the_web_page) {
  FakeSettingsStore store;
  SettingsManager settings(store);
  settings.begin();
  DeviceStatus st;
  st.startupProblem = "0.12.1 stopped at Matter starting";
  const std::string json = web_api::stateJson(settings, st);
  CHECK(json.find("\"startupProblem\":\"0.12.1 stopped at Matter starting\"") != std::string::npos);
}
