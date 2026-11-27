// Acceptance tests W1-W9 for wheels.h: explicit manual wheel assignment with
// confirm and undo. RSSI never appears in this model: a binding exists only
// because an operator staged and confirmed it (TPMS-003).
#include <cstring>

#include "fixtures.h"
#include "harness.h"
#include "tpms/state.h"
#include "tpms/wheels.h"

using tpms_fixture::decode_payload;
using tpms_fixture::real_sleep_payload;

namespace {

TEST_CASE("host/wheels_fresh_state_is_fully_unassigned", wheels_fresh_state) {
  // W1: nothing is bound without an explicit operator action.
  tpms::WheelAssignment wheels;
  CHECK(wheels.assigned_count() == 0);
  for (uint8_t slot = 0; slot < 4; ++slot) {
    CHECK(wheels.wheel_of(slot) == tpms::Wheel::unassigned);
    CHECK(!wheels.slot_assigned(slot));
  }
  CHECK(wheels.slot_of(tpms::Wheel::front_left) == tpms::kNoSlot);
  CHECK(wheels.slot_of(tpms::Wheel::front_right) == tpms::kNoSlot);
  CHECK(wheels.slot_of(tpms::Wheel::rear_left) == tpms::kNoSlot);
  CHECK(wheels.slot_of(tpms::Wheel::rear_right) == tpms::kNoSlot);
  CHECK(!wheels.has_pending());
  CHECK(!wheels.undo());
  return true;
}

TEST_CASE("host/wheels_staged_binding_is_pending_only", wheels_staged_is_pending) {
  // W2: staging changes no committed binding.
  tpms::WheelAssignment wheels;
  CHECK(wheels.stage(tpms::Wheel::front_left, 2));
  CHECK(wheels.has_pending());
  CHECK(wheels.pending_wheel() == tpms::Wheel::front_left);
  CHECK(wheels.pending_slot() == 2);
  CHECK(wheels.pending_is_clear() == false);
  CHECK(wheels.wheel_of(2) == tpms::Wheel::unassigned);
  CHECK(wheels.slot_of(tpms::Wheel::front_left) == tpms::kNoSlot);
  CHECK(wheels.assigned_count() == 0);
  return true;
}

TEST_CASE("host/wheels_confirm_applies_binding", wheels_confirm_applies) {
  // W3: confirm applies exactly one pending binding; one wheel per slot and
  // one slot per wheel.
  tpms::WheelAssignment wheels;
  CHECK(wheels.stage(tpms::Wheel::front_left, 2));
  CHECK(wheels.confirm());
  CHECK(!wheels.has_pending());
  CHECK(wheels.wheel_of(2) == tpms::Wheel::front_left);
  CHECK(wheels.slot_of(tpms::Wheel::front_left) == 2);
  CHECK(wheels.slot_assigned(2));
  CHECK(wheels.assigned_count() == 1);
  CHECK(!wheels.confirm());  // nothing staged anymore
  return true;
}

TEST_CASE("host/wheels_rebinding_moves_wheel_and_frees_slot", wheels_rebind_moves) {
  // W4: moving FL to another slot frees the old slot.
  tpms::WheelAssignment wheels;
  CHECK(wheels.stage(tpms::Wheel::front_left, 2));
  CHECK(wheels.confirm());
  CHECK(wheels.stage(tpms::Wheel::front_left, 3));
  CHECK(wheels.confirm());
  CHECK(wheels.wheel_of(2) == tpms::Wheel::unassigned);
  CHECK(!wheels.slot_assigned(2));
  CHECK(wheels.wheel_of(3) == tpms::Wheel::front_left);
  CHECK(wheels.assigned_count() == 1);
  return true;
}

TEST_CASE("host/wheels_undo_restores_previous_mapping", wheels_undo_restores) {
  // W5: undo restores the exact previous mapping, one level deep.
  tpms::WheelAssignment wheels;
  CHECK(wheels.stage(tpms::Wheel::front_left, 2));
  CHECK(wheels.confirm());
  CHECK(wheels.stage(tpms::Wheel::front_right, 1));
  CHECK(wheels.confirm());
  CHECK(wheels.stage(tpms::Wheel::front_right, 3));  // move FR
  CHECK(wheels.confirm());
  CHECK(wheels.undo());
  CHECK(wheels.wheel_of(1) == tpms::Wheel::front_right);
  CHECK(wheels.wheel_of(3) == tpms::Wheel::unassigned);
  CHECK(wheels.wheel_of(2) == tpms::Wheel::front_left);
  CHECK(wheels.assigned_count() == 2);
  CHECK(!wheels.undo());  // single level: nothing older to restore
  CHECK(wheels.wheel_of(2) == tpms::Wheel::front_left);  // unchanged
  return true;
}

TEST_CASE("host/wheels_cancel_drops_pending", wheels_cancel_drops) {
  // W6: cancel drops a staged binding without changing anything.
  tpms::WheelAssignment wheels;
  CHECK(wheels.stage(tpms::Wheel::rear_left, 0));
  wheels.cancel();
  CHECK(!wheels.has_pending());
  CHECK(wheels.assigned_count() == 0);
  CHECK(wheels.wheel_of(0) == tpms::Wheel::unassigned);
  return true;
}

TEST_CASE("host/wheels_displaced_wheel_freed_on_confirm", wheels_displace) {
  // W7: confirming FL onto a slot that carries FR frees FR (one wheel per
  // slot; the operator explicitly chose the replacement).
  tpms::WheelAssignment wheels;
  CHECK(wheels.stage(tpms::Wheel::front_right, 1));
  CHECK(wheels.confirm());
  CHECK(wheels.stage(tpms::Wheel::front_left, 1));
  CHECK(wheels.confirm());
  CHECK(wheels.wheel_of(1) == tpms::Wheel::front_left);
  CHECK(wheels.slot_of(tpms::Wheel::front_right) == tpms::kNoSlot);
  CHECK(wheels.assigned_count() == 1);
  // undo restores the displaced binding
  CHECK(wheels.undo());
  CHECK(wheels.wheel_of(1) == tpms::Wheel::front_right);
  return true;
}

TEST_CASE("host/wheels_clear_all_is_staged_and_undoable", wheels_clear_all) {
  // W8: clear-all is staged and confirmed like any binding, and undoable.
  tpms::WheelAssignment wheels;
  CHECK(wheels.stage(tpms::Wheel::front_left, 2));
  CHECK(wheels.confirm());
  CHECK(wheels.stage(tpms::Wheel::front_right, 1));
  CHECK(wheels.confirm());
  CHECK(wheels.stage_clear());
  CHECK(wheels.has_pending());
  CHECK(wheels.pending_is_clear());
  CHECK(wheels.assigned_count() == 2);  // unchanged until confirm
  CHECK(wheels.confirm());
  CHECK(wheels.assigned_count() == 0);
  CHECK(wheels.wheel_of(2) == tpms::Wheel::unassigned);
  CHECK(wheels.wheel_of(1) == tpms::Wheel::unassigned);
  CHECK(wheels.undo());
  CHECK(wheels.wheel_of(2) == tpms::Wheel::front_left);
  CHECK(wheels.wheel_of(1) == tpms::Wheel::front_right);
  CHECK(wheels.assigned_count() == 2);
  return true;
}

TEST_CASE("host/wheels_rejects_invalid_input", wheels_invalid_input) {
  // W9: invalid wheel or slot values are refused without state change.
  tpms::WheelAssignment wheels;
  CHECK(!wheels.stage(tpms::Wheel::unassigned, 0));
  CHECK(!wheels.stage(tpms::Wheel::front_left, 4));
  CHECK(!wheels.stage(tpms::Wheel::front_left, 255));
  CHECK(!wheels.stage_clear());  // nothing bound: nothing to clear
  CHECK(!wheels.has_pending());
  CHECK(wheels.assigned_count() == 0);
  return true;
}

TEST_CASE("host/wheels_names_round_trip", wheels_names) {
  // Wheel words are explicit, short and unambiguous; parsing is
  // case-insensitive so the console is forgiving.
  CHECK(std::strcmp(tpms::wheel_name(tpms::Wheel::front_left), "FL") == 0);
  CHECK(std::strcmp(tpms::wheel_name(tpms::Wheel::front_right), "FR") == 0);
  CHECK(std::strcmp(tpms::wheel_name(tpms::Wheel::rear_left), "RL") == 0);
  CHECK(std::strcmp(tpms::wheel_name(tpms::Wheel::rear_right), "RR") == 0);
  CHECK(std::strcmp(tpms::wheel_name(tpms::Wheel::unassigned), "--") == 0);
  CHECK(tpms::wheel_from_name("FL") == tpms::Wheel::front_left);
  CHECK(tpms::wheel_from_name("fr") == tpms::Wheel::front_right);
  CHECK(tpms::wheel_from_name("Rl") == tpms::Wheel::rear_left);
  CHECK(tpms::wheel_from_name("rr") == tpms::Wheel::rear_right);
  CHECK(tpms::wheel_from_name("XX") == tpms::Wheel::unassigned);
  CHECK(tpms::wheel_from_name(nullptr) == tpms::Wheel::unassigned);
  return true;
}

}  // namespace

// ---------------------------------------------------------------------------
// Candidate displacement policy (supervisor blocker fix): neighbors cannot
// starve out the real tyres, wheel-bound slots are never evicted, and
// signal strength is not an input.
// ---------------------------------------------------------------------------

namespace {

tpms::SensorSlot heard_slot(uint8_t index, uint32_t last_seen_ms) {
  tpms::SensorSlot slot(index, tpms::SlotConfig{});
  slot.observe(decode_payload(real_sleep_payload(), tpms::kDefaultProfile,
                              tpms::Source::replay, -70, last_seen_ms));
  return slot;
}

}  // namespace

TEST_CASE("host/wheels_displacement_refuses_fresh_neighbors",
          wheels_displacement_neighbors) {
  // W10: all four slots held by fresh unbound neighbors (heard 1s ago,
  // quiet threshold 2 min): no displacement — the new sensor is counted
  // as extra instead.
  tpms::SensorSlot s0 = heard_slot(0, 99000);
  tpms::SensorSlot s1 = heard_slot(1, 99000);
  tpms::SensorSlot s2 = heard_slot(2, 99000);
  tpms::SensorSlot s3 = heard_slot(3, 99000);
  const tpms::SensorSlot* slots[4] = {&s0, &s1, &s2, &s3};
  tpms::WheelAssignment wheels;
  CHECK(tpms::choose_displacement_slot(slots, 4, wheels, 100000, 120000) ==
        tpms::kNoSlot);
  return true;
}

TEST_CASE("host/wheels_displacement_takes_quietest_unbound",
          wheels_displacement_late_sensor) {
  // W11: slot 2 has been quiet for 10 minutes, the others are fresh —
  // the late real sensor takes slot 2.
  tpms::SensorSlot s0 = heard_slot(0, 99000);
  tpms::SensorSlot s1 = heard_slot(1, 99000);
  tpms::SensorSlot s2 = heard_slot(2, 40000);  // quiet 60s ago
  tpms::SensorSlot s3 = heard_slot(3, 99000);
  const tpms::SensorSlot* slots[4] = {&s0, &s1, &s2, &s3};
  tpms::WheelAssignment wheels;
  CHECK(tpms::choose_displacement_slot(slots, 4, wheels, 100000, 50000) == 2);
  return true;
}

TEST_CASE("host/wheels_displacement_never_evicts_bound",
          wheels_displacement_bound_preserved) {
  // W12: even a long-quiet WHEEL-BOUND slot is never evicted; only the
  // quiet unbound slot may go. A fully bound table refuses outright.
  tpms::SensorSlot s0 = heard_slot(0, 1000);   // bound, quiet 99s
  tpms::SensorSlot s1 = heard_slot(1, 99000);  // fresh neighbor
  tpms::SensorSlot s2 = heard_slot(2, 30000);  // unbound, quiet 70s
  const tpms::SensorSlot* slots[3] = {&s0, &s1, &s2};
  tpms::WheelAssignment wheels;
  CHECK(wheels.stage(tpms::Wheel::front_left, 0));
  CHECK(wheels.confirm());
  CHECK(tpms::choose_displacement_slot(slots, 3, wheels, 100000, 50000) == 2);

  tpms::WheelAssignment all_bound;
  CHECK(all_bound.stage(tpms::Wheel::front_left, 0));
  CHECK(all_bound.confirm());
  CHECK(all_bound.stage(tpms::Wheel::front_right, 1));
  CHECK(all_bound.confirm());
  CHECK(all_bound.stage(tpms::Wheel::rear_left, 2));
  CHECK(all_bound.confirm());
  CHECK(tpms::choose_displacement_slot(slots, 3, all_bound, 100000, 0) ==
        tpms::kNoSlot);  // nothing unbound, even with quiet_ms 0
  return true;
}

TEST_CASE("host/wheels_displacement_prefers_longest_quiet",
          wheels_displacement_staleness_order) {
  // W13: two quiet unbound candidates — the one quiet for 12 minutes is
  // chosen over the one quiet for 5 minutes.
  tpms::SensorSlot s0 = heard_slot(0, 700000);  // quiet 5m
  tpms::SensorSlot s1 = heard_slot(1, 280000);  // quiet 12m
  tpms::SensorSlot s2 = heard_slot(2, 999000);  // fresh neighbor
  tpms::SensorSlot s3 = heard_slot(3, 999000);  // fresh neighbor
  const tpms::SensorSlot* slots[4] = {&s0, &s1, &s2, &s3};
  tpms::WheelAssignment wheels;
  CHECK(tpms::choose_displacement_slot(slots, 4, wheels, 1000000, 240000) ==
        1);
  return true;
}
