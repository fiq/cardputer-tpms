// Acceptance tests S9-S12, S18 and S19 for state.h and report.h.
#include <cstdio>
#include <cstring>
#include <vector>

#include "fixtures.h"
#include "harness.h"
#include "tpms/protocol.h"
#include "tpms/report.h"
#include "tpms/state.h"

using tpms_fixture::decode_payload;
using tpms_fixture::nominal_awake_payload;
using tpms_fixture::real_sleep_payload;

namespace {

tpms::Reading awake_at(uint32_t ms) {
  return decode_payload(nominal_awake_payload(), tpms::kDefaultProfile,
                        tpms::Source::advertisement, -61, ms);
}

tpms::Reading sleep_at(uint32_t ms) {
  return decode_payload(real_sleep_payload(), tpms::kDefaultProfile,
                        tpms::Source::replay, 0, ms);
}

}  // namespace

TEST_CASE("host/state_stale_after_window", state_stale_after_window) {
  // S9: a measurement older than the freshness window reports stale + age.
  tpms::SensorSlot slot(0, tpms::SlotConfig{});
  slot.observe(awake_at(1000));

  tpms::SensorSlot::Status status = slot.status(1000);
  CHECK(status.freshness == tpms::Freshness::fresh);
  CHECK(status.has_measurement);
  CHECK(status.measurement_age_ms == 0);

  status = slot.status(601000);  // exactly at the 600000 ms window: still fresh
  CHECK(status.freshness == tpms::Freshness::fresh);
  CHECK(status.measurement_age_ms == 600000);

  status = slot.status(601001);  // one millisecond past the window
  CHECK(status.freshness == tpms::Freshness::stale);
  CHECK(status.has_measurement);
  CHECK(status.measurement_age_ms == 600001);
  CHECK(status.last.has_pressure);
  CHECK(status.ever_heard);
  return true;
}

TEST_CASE("host/state_sleep_only_is_missing_not_zero",
          state_sleep_only_is_missing_not_zero) {
  // S10: sleep-only slot is missing with no measurement, never zero.
  tpms::SensorSlot slot(0, tpms::SlotConfig{});
  slot.observe(sleep_at(1000));

  const tpms::SensorSlot::Status status = slot.status(2000);
  CHECK(status.freshness == tpms::Freshness::missing);
  CHECK(!status.has_measurement);
  CHECK(status.measurement_age_ms == 0);
  CHECK(status.ever_heard);
  CHECK(status.heard_age_ms == 1000);
  CHECK(!status.last.has_pressure);
  CHECK(!status.last.has_temperature);
  CHECK(!status.last.has_battery);
  CHECK(status.last.outcome == tpms::Outcome::asleep);

  char line[256];
  tpms::format_slot_line(slot, 2000, line, sizeof(line));
  CHECK_CONTAINS(line, "state=missing");
  CHECK_CONTAINS(line, "pressure=unavailable");
  CHECK_NOT_CONTAINS(line, "pressure=0.0kPa");
  return true;
}

TEST_CASE("host/report_fresh_line_carries_source_and_age",
          report_fresh_line_carries_source_and_age) {
  // S11: fresh measurement line with values, units, source and age.
  tpms::SensorSlot slot(0, tpms::SlotConfig{});
  slot.observe(awake_at(5000));

  const tpms::SensorSlot::Status status = slot.status(7000);
  CHECK(status.freshness == tpms::Freshness::fresh);
  CHECK(status.measurement_age_ms == 2000);

  char line[256];
  const size_t written = tpms::format_slot_line(slot, 7000, line, sizeof(line));
  CHECK(written > 0);
  CHECK(written < sizeof(line));
  CHECK_CONTAINS(line, "slot=0");
  CHECK_CONTAINS(line, "state=fresh");
  CHECK_CONTAINS(line, "age=2000ms");
  CHECK_CONTAINS(line, "pressure=290.0kPa");
  CHECK_CONTAINS(line, "temperature=22.0C");
  CHECK_CONTAINS(line, "battery=3.050V");
  CHECK_CONTAINS(line, "source=advertisement");
  CHECK_NOT_CONTAINS(line, "unavailable");
  return true;
}

TEST_CASE("host/report_missing_battery_is_unavailable",
          report_missing_battery_is_unavailable) {
  // S12: no battery field on the retained frame -> unavailable, no number.
  tpms::SensorSlot slot(0, tpms::SlotConfig{});
  slot.observe(sleep_at(1000));

  char line[256];
  tpms::format_slot_line(slot, 1000, line, sizeof(line));
  CHECK_CONTAINS(line, "battery=unavailable");
  CHECK_NOT_CONTAINS(line, "battery=0.000V");
  CHECK_NOT_CONTAINS(line, "battery=0V");
  CHECK_CONTAINS(line, "pressure=unavailable");
  CHECK_CONTAINS(line, "temperature=unavailable");
  return true;
}

TEST_CASE("host/report_sleep_after_measurement_keeps_values",
          report_sleep_after_measurement_keeps_values) {
  // TPMS-003 (D-core): a sleep frame after an awake frame updates
  // heard-ness but must not erase the measured values, and the two ages
  // stay separate (measurement age vs packet age).
  tpms::SensorSlot slot(0, tpms::SlotConfig{});
  slot.observe(awake_at(1000));   // measurement
  slot.observe(sleep_at(5000));   // later sleep frame: still heard

  const tpms::SensorSlot::Status status = slot.status(9000);
  CHECK(status.freshness == tpms::Freshness::fresh);
  CHECK(status.has_measurement);
  CHECK(status.measurement_age_ms == 8000);  // 9000 - 1000
  CHECK(status.heard_age_ms == 4000);        // 9000 - 5000
  CHECK(status.last_measurement.has_pressure);
  CHECK(status.last_measurement.has_battery);
  CHECK(status.last_measurement.battery_volts > 3.0F);
  CHECK(!status.last.has_pressure);  // last retained frame is the sleep one

  char line[256];
  tpms::format_slot_line(slot, 9000, line, sizeof(line));
  CHECK_CONTAINS(line, "state=fresh");
  CHECK_CONTAINS(line, "age=8000ms");
  CHECK_CONTAINS(line, "pressure=290.0kPa");
  CHECK_CONTAINS(line, "temperature=22.0C");
  CHECK_CONTAINS(line, "battery=3.050V");
  CHECK_NOT_CONTAINS(line, "unavailable");
  return true;
}

TEST_CASE("host/activity_sleep_only_counters", activity_sleep_only_counters) {
  // S18: repeated three-byte sleep frames: sleep adverts only, no measurement.
  tpms::SensorSlot slot(0, tpms::SlotConfig{});
  slot.observe(sleep_at(1000));
  slot.observe(sleep_at(1100));
  slot.observe(sleep_at(1300));

  const tpms::ActivityCounters& activity = slot.activity();
  CHECK(activity.advertisement_count == 3);
  CHECK(activity.sleep_count == 3);
  CHECK(activity.awake_count == 0);
  CHECK(activity.rejected_count == 0);
  CHECK(activity.first_seen_ms == 1000);
  CHECK(activity.last_seen_ms == 1300);
  CHECK(activity.last_measurement_ms == 0);
  CHECK(activity.awake_window_ms == 0);
  CHECK(!slot.status(1300).has_measurement);

  char line[256];
  tpms::format_activity_line(slot, 1300, line, sizeof(line));
  CHECK_CONTAINS(line, "adverts=3");
  CHECK_CONTAINS(line, "sleep=3");
  CHECK_CONTAINS(line, "awake=0");
  CHECK_CONTAINS(line, "rejected=0");
  CHECK_CONTAINS(line, "awake_window=0ms");
  return true;
}

TEST_CASE("host/activity_awake_after_gap", activity_awake_after_gap) {
  // S19: sleep, a long gap, then two awake frames.
  tpms::SensorSlot slot(0, tpms::SlotConfig{});
  slot.observe(sleep_at(1000));
  slot.observe(awake_at(10000));
  slot.observe(awake_at(12000));

  const tpms::ActivityCounters& activity = slot.activity();
  CHECK(activity.advertisement_count == 3);
  CHECK(activity.sleep_count == 1);
  CHECK(activity.awake_count == 2);
  CHECK(activity.rejected_count == 0);
  CHECK(activity.first_seen_ms == 1000);
  CHECK(activity.last_seen_ms == 12000);
  CHECK(activity.last_measurement_ms == 12000);
  CHECK(activity.awake_window_ms == 2000);

  const tpms::SensorSlot::Status status = slot.status(12000);
  CHECK(status.freshness == tpms::Freshness::fresh);
  CHECK(status.has_measurement);
  CHECK(status.measurement_age_ms == 0);

  char line[256];
  tpms::format_activity_line(slot, 12000, line, sizeof(line));
  CHECK_CONTAINS(line, "adverts=3");
  CHECK_CONTAINS(line, "sleep=1");
  CHECK_CONTAINS(line, "awake=2");
  CHECK_CONTAINS(line, "first_seen=11000ms ago");
  CHECK_CONTAINS(line, "last_seen=0ms ago");
  CHECK_CONTAINS(line, "awake_window=2000ms");
  return true;
}
