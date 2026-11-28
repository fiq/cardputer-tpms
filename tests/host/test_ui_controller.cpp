// Acceptance tests K1-K12 + KE1 for ui_controller.h (journey IA v2),
// including accidental inputs, the single-binding invariant and the
// KeyEdges debouncer that makes a held enter unable to stage-and-confirm.
// The controller has no transport surface at all, so no key sequence can
// reach the radio — the diag path stays behind its own gate.
#include "harness.h"
#include "tpms/ui_controller.h"
#include "tpms/wheels.h"

namespace {

using tpms::UiController;
using tpms::UiKey;
using tpms::UiMode;
using tpms::Wheel;

// Identity row map: list position p -> registry index p, matching the
// pre-TPMS-004 listing semantics these journeys were written against.
// The firmware refreshes the map every loop; host tests stage it
// explicitly after constructing a controller used with rows > 0.
void map_rows(tpms::UiController& ui, uint8_t n) {
  uint8_t idx[tpms::kRegistryMax];
  for (uint8_t i = 0; i < n; ++i) {
    idx[i] = i;
  }
  ui.set_row_map(idx, n);
}

bool single_binding_invariant(const UiController& ui) {
  bool seen[4] = {false, false, false, false};
  const Wheel order[tpms::kWheelCount] = {
      Wheel::front_left, Wheel::front_right, Wheel::rear_left,
      Wheel::rear_right};
  for (Wheel w : order) {
    const uint8_t slot = ui.wheels().slot_of(w);
    if (slot == tpms::kNoSlot) {
      continue;
    }
    if (slot >= 4 || seen[slot]) {
      return false;
    }
    seen[slot] = true;
    if (ui.wheels().wheel_of(slot) != w) {
      return false;
    }
  }
  return true;
}

TEST_CASE("host/ui_boot_is_discover_no_pending", ui_boot_state) {
  // K1: the controller starts on DISCOVER, nothing staged.
  UiController ui;
  CHECK(ui.mode() == UiMode::discover);
  CHECK(ui.selected() == 0);
  CHECK(!ui.wheels().has_pending());
  CHECK(ui.wheels().assigned_count() == 0);
  return true;
}

TEST_CASE("host/ui_discover_select_and_enter_opens_assign", ui_discover) {
  // K2: up/down clamp to seen sensors; enter opens ASSIGN with the
  // selected candidate; enter with no sensors is a no-op.
  UiController ui;
  map_rows(ui, 3);
  ui.key(UiKey::down, 3);
  ui.key(UiKey::down, 3);
  ui.key(UiKey::down, 3);
  CHECK(ui.selected() == 2);  // clamped to slot_count-1
  ui.key(UiKey::up, 3);
  CHECK(ui.selected() == 1);
  ui.key(UiKey::enter, 3);
  CHECK(ui.mode() == UiMode::assign);
  CHECK(ui.candidate() == 1);

  UiController empty;
  empty.key(UiKey::enter, 0);  // empty discover: defined no-op
  CHECK(empty.mode() == UiMode::discover);
  return true;
}

TEST_CASE("host/ui_assign_arrows_move_wheel_cursor", ui_assign_cursor) {
  // K3: arrows move the wheel cursor in car order, no wrap.
  UiController ui;
  map_rows(ui, 2);
  ui.key(UiKey::enter, 2);  // -> assign
  CHECK(ui.wheel_cursor() == 0);
  ui.key(UiKey::right, 2);
  CHECK(ui.wheel_cursor() == 1);
  ui.key(UiKey::down, 2);
  CHECK(ui.wheel_cursor() == 3);
  ui.key(UiKey::right, 2);  // no wrap
  CHECK(ui.wheel_cursor() == 3);
  ui.key(UiKey::down, 2);   // no wrap
  CHECK(ui.wheel_cursor() == 3);
  ui.key(UiKey::up, 2);
  ui.key(UiKey::left, 2);
  CHECK(ui.wheel_cursor() == 0);
  ui.key(UiKey::up, 2);     // no wrap
  CHECK(ui.wheel_cursor() == 0);
  return true;
}

TEST_CASE("host/ui_two_enters_stage_then_confirm", ui_two_enters) {
  // K4: enter stages (banner visible, nothing committed); the second
  // enter confirms and navigates to COMPARE with that wheel selected.
  UiController ui;
  map_rows(ui, 2);
  ui.key(UiKey::enter, 2);   // discover -> assign
  ui.key(UiKey::enter, 2);   // stage FL = S0
  CHECK(ui.wheels().has_pending());
  CHECK(ui.wheels().assigned_count() == 0);  // staged only
  ui.key(UiKey::enter, 2);   // confirm
  CHECK(!ui.wheels().has_pending());
  CHECK(ui.wheels().assigned_count() == 1);
  CHECK(ui.wheels().wheel_of(0) == Wheel::front_left);
  CHECK(ui.mode() == UiMode::compare);
  CHECK(ui.compare_cursor() == 0);  // landed on the assigned wheel
  CHECK(single_binding_invariant(ui));
  return true;
}

TEST_CASE("host/ui_esc_cancels_staged_or_returns", ui_esc_cancels) {
  // K5: esc with a staged change cancels it and stays; esc without a
  // staged change returns to DISCOVER.
  UiController ui;
  map_rows(ui, 2);
  ui.key(UiKey::enter, 2);  // assign
  ui.key(UiKey::enter, 2);  // staged
  ui.key(UiKey::back, 2);
  CHECK(ui.mode() == UiMode::assign);  // stays to retry
  CHECK(!ui.wheels().has_pending());
  CHECK(ui.wheels().assigned_count() == 0);
  ui.key(UiKey::back, 2);
  CHECK(ui.mode() == UiMode::discover);
  return true;
}

TEST_CASE("host/ui_undo_reverts_from_any_mode", ui_undo_reverts) {
  // K6: 'u' undoes the last confirmed change from any mode.
  UiController ui;
  map_rows(ui, 2);
  ui.key(UiKey::enter, 2);
  ui.key(UiKey::enter, 2);
  ui.key(UiKey::enter, 2);  // confirmed, now in compare
  CHECK(ui.wheels().assigned_count() == 1);
  ui.key(UiKey::undo_key, 2);
  CHECK(ui.wheels().assigned_count() == 0);
  CHECK(ui.wheels().wheel_of(0) == Wheel::unassigned);
  CHECK(single_binding_invariant(ui));
  return true;
}

TEST_CASE("host/ui_compare_enter_and_wheel_view", ui_compare_detail) {
  // K7: COMPARE enter on a bound wheel opens WHEEL for its slot; up/down
  // cycle; esc returns to COMPARE; enter on an UNASSIGNED wheel is a
  // no-op (stays in compare, changes nothing).
  UiController ui;
  map_rows(ui, 2);
  ui.key(UiKey::enter, 2);
  ui.key(UiKey::enter, 2);
  ui.key(UiKey::enter, 2);  // FL=S0 confirmed, in compare on FL
  ui.key(UiKey::enter, 2);  // open WHEEL of FL
  CHECK(ui.mode() == UiMode::wheel);
  CHECK(ui.wheel_slot() == 0);
  ui.key(UiKey::down, 2);
  CHECK(ui.wheel_slot() == 1);
  ui.key(UiKey::back, 2);
  CHECK(ui.mode() == UiMode::compare);

  ui.key(UiKey::right, 2);  // cursor FR (unassigned)
  ui.key(UiKey::enter, 2);  // no-op
  CHECK(ui.mode() == UiMode::compare);
  CHECK(single_binding_invariant(ui));
  return true;
}

TEST_CASE("host/ui_paging_with_c_and_x", ui_paging) {
  // K8: dedicated page keys; arrows never page (review finding 1).
  UiController ui;
  map_rows(ui, 2);
  ui.key(UiKey::compare_key, 2);
  CHECK(ui.mode() == UiMode::compare);
  ui.key(UiKey::right, 2);  // cursor motion only, never paging
  CHECK(ui.mode() == UiMode::compare);
  ui.key(UiKey::diag_key, 2);
  CHECK(ui.mode() == UiMode::diag);
  ui.key(UiKey::back, 2);
  CHECK(ui.mode() == UiMode::discover);
  ui.key(UiKey::diag_key, 2);
  ui.key(UiKey::compare_key, 2);  // diag -> discover via c as well
  CHECK(ui.mode() == UiMode::discover);
  return true;
}

TEST_CASE("host/ui_accidental_keys_change_nothing", ui_accidental) {
  // K9: unknown keys map to none and leave state untouched; a chaotic
  // sequence keeps the single-binding invariant.
  UiController ui;
  map_rows(ui, 2);
  const UiKey chaos[] = {
      UiKey::none, UiKey::left, UiKey::up, UiKey::none, UiKey::enter,
      UiKey::none, UiKey::back, UiKey::right, UiKey::down, UiKey::back,
      UiKey::undo_key, UiKey::none, UiKey::enter, UiKey::back, UiKey::none,
  };
  for (UiKey k : chaos) {
    ui.key(k, 2);
    CHECK(single_binding_invariant(ui));
  }
  CHECK(ui.wheels().assigned_count() == 0);
  CHECK(!ui.wheels().has_pending());

  // A staged change survives random keys: only enter or esc resolve it.
  UiController ui2;
  map_rows(ui2, 2);
  CHECK(ui2.console_stage(Wheel::front_left, 0, 2));
  ui2.key(UiKey::none, 2);
  ui2.key(UiKey::down, 2);
  ui2.key(UiKey::left, 2);
  CHECK(ui2.wheels().has_pending());
  CHECK(ui2.wheels().assigned_count() == 0);
  return true;
}

TEST_CASE("host/ui_console_and_keyboard_share_semantics", ui_console_parity) {
  // K10: the console entry points drive the same state machine.
  UiController ui;
  map_rows(ui, 2);
  CHECK(ui.console_stage(Wheel::rear_right, 1, 2));
  CHECK(ui.wheels().has_pending());
  CHECK(!ui.console_stage(Wheel::rear_right, 5, 2));  // out of range
  CHECK(ui.console_confirm());
  CHECK(ui.wheels().assigned_count() == 1);
  CHECK(ui.wheels().wheel_of(1) == Wheel::rear_right);

  ui.console_detail(1, 2);
  CHECK(ui.mode() == UiMode::wheel);
  CHECK(ui.wheel_slot() == 1);
  ui.console_detail(tpms::kNoSlot, 2);
  CHECK(ui.mode() == UiMode::compare);

  CHECK(ui.console_undo());
  CHECK(ui.wheels().assigned_count() == 0);
  return true;
}

TEST_CASE("host/ui_rebinding_evicts_prior_binding", ui_evict) {
  // K12: confirming a candidate onto a wheel that already carries a
  // sensor evicts the prior binding (one wheel per slot).
  UiController ui;
  map_rows(ui, 2);
  CHECK(ui.console_stage(Wheel::front_left, 0, 2));
  CHECK(ui.console_confirm());  // FL = S0
  CHECK(ui.console_stage(Wheel::front_left, 1, 2));
  CHECK(ui.console_confirm());  // FL = S1, S0 evicted
  CHECK(ui.wheels().wheel_of(0) == Wheel::unassigned);
  CHECK(ui.wheels().wheel_of(1) == Wheel::front_left);
  CHECK(ui.wheels().assigned_count() == 1);
  CHECK(single_binding_invariant(ui));
  CHECK(ui.console_undo());
  CHECK(ui.wheels().wheel_of(0) == Wheel::front_left);
  return true;
}

TEST_CASE("host/ui_quadrant_slot_order", ui_quadrant_slot) {
  static const uint8_t idx3[3] = {0, 1, 2};
  // K11: quadrant-to-sensor mapping stays deterministic slot order.
  tpms::WheelAssignment wheels;
  CHECK(tpms::quadrant_slot(0, wheels, idx3, 3) == 0);
  CHECK(tpms::quadrant_slot(1, wheels, idx3, 3) == 1);
  CHECK(tpms::quadrant_slot(2, wheels, idx3, 3) == 2);
  CHECK(tpms::quadrant_slot(3, wheels, idx3, 3) == tpms::kNoRegistryIndex);

  CHECK(wheels.stage(Wheel::rear_left, 1));
  CHECK(wheels.confirm());
  CHECK(tpms::quadrant_slot(0, wheels, idx3, 3) == 0);
  CHECK(tpms::quadrant_slot(1, wheels, idx3, 3) == 2);
  CHECK(tpms::quadrant_slot(2, wheels, idx3, 3) == 1);
  CHECK(tpms::quadrant_slot(3, wheels, idx3, 3) == tpms::kNoRegistryIndex);
  return true;
}

TEST_CASE("host/ui_key_edges_held_key_fires_once", ui_key_edges) {
  // KE1 (review finding 4): a held key produces exactly one event, so a
  // held enter can never stage and confirm in one hold.
  tpms::KeyEdges edges;
  // Nothing held.
  CHECK(edges.feed(false, false, false, false, false, false, false, false,
                   false, false) == UiKey::none);
  // Enter pressed and held across three polls: exactly one enter edge.
  CHECK(edges.feed(false, false, false, false, true, false, false, false,
                   false, false) == UiKey::enter);
  CHECK(edges.feed(false, false, false, false, true, false, false, false,
                   false, false) == UiKey::none);
  CHECK(edges.feed(false, false, false, false, true, false, false, false,
                   false, false) == UiKey::none);
  // Released, pressed again: a second event (a real second press).
  CHECK(edges.feed(false, false, false, false, false, false, false, false,
                   false, false) == UiKey::none);
  CHECK(edges.feed(false, false, false, false, true, false, false, false,
                   false, false) == UiKey::enter);
  // Two keys newly pressed in one poll: exactly one event (first wins).
  CHECK(edges.feed(true, false, false, false, false, true, false, false,
                   false, false) != UiKey::none);
  return true;
}

TEST_CASE("host/ui_release_is_staged_and_confirmed", ui_release_staged) {
  // K13 (supervisor fix): the operator can free an UNBOUND candidate slot
  // so a late real sensor can enter; a wheel-bound slot is refused; esc
  // cancels; enter confirms and the firmware consumes the release.
  UiController ui;
  map_rows(ui, 4);
  // Four fresh neighbors hold all slots (W10's starvation case) — the
  // operator selects S2 and stages its release.
  ui.key(UiKey::down, 4);
  ui.key(UiKey::down, 4);  // selected = S2
  ui.key(UiKey::release_key, 4);
  CHECK(ui.has_pending_release());
  CHECK(ui.pending_release() == 2);
  CHECK(ui.mode() == UiMode::discover);
  // Esc cancels the staged release.
  ui.key(UiKey::back, 4);
  CHECK(!ui.has_pending_release());
  // Stage again, confirm: the firmware consumes the release exactly once
  // and the slot number survives until then (reviewer finding 1).
  ui.key(UiKey::release_key, 4);
  ui.key(UiKey::enter, 4);
  CHECK(ui.has_pending_release());          // staged release lingers...
  CHECK(ui.consume_confirmed_release() == 2); // ...until applied: slot 2
  CHECK(!ui.has_pending_release());          // then fully cleared
  CHECK(ui.consume_confirmed_release() == tpms::kNoSlot);  // exactly once
  return true;
}

TEST_CASE("host/ui_release_refuses_bound_and_out_of_range", ui_release_refuses) {
  // K14: a wheel-bound slot is never releaseable; neither is a slot that
  // does not exist.
  UiController ui;
  map_rows(ui, 4);
  CHECK(ui.console_stage(Wheel::front_left, 1, 4));
  CHECK(ui.console_confirm());  // FL = S1
  CHECK(!ui.stage_release(1, 4));   // bound: refused
  CHECK(!ui.has_pending_release());
  CHECK(!ui.stage_release(9, 4));   // out of range: refused
  CHECK(!ui.stage_release(3, 2));   // beyond seen sensors: refused
  CHECK(ui.stage_release(0, 4));     // unbound: allowed
  CHECK(ui.pending_release() == 0);
  return true;
}
}  // namespace

TEST_CASE("host/ui_enter_bound_opens_big", ui_enter_bound_opens_big) {
  // RC2/UI5: enter on a wheel-bound row opens the BIG focused view and
  // changes no binding.
  UiController ui;
  map_rows(ui, 3);
  CHECK(ui.console_stage(Wheel::front_left, 1, 3));
  CHECK(ui.console_confirm());
  ui.key(UiKey::down, 3);  // select row 1 (the bound row)
  CHECK(ui.selected() == 1);
  ui.key(UiKey::enter, 3);
  CHECK(ui.mode() == UiMode::wheel);
  CHECK(ui.wheel_slot() == 1);
  CHECK(ui.wheels().slot_of(Wheel::front_left) == 1);
  CHECK(ui.wheels().assigned_count() == 1);
  return true;
}

TEST_CASE("host/ui_release_stays_on_its_registry_row", ui_release_stays_row) {
  // Staged releases hold the REGISTRY INDEX resolved at stage time: a row
  // shift between stage and confirm can never free a different sensor.
  UiController ui;
  const uint8_t rows_before[3] = {0, 1, 2};
  ui.set_row_map(rows_before, 3);
  CHECK(ui.stage_release(1, 3));
  CHECK(ui.pending_release_index() == 1);
  // Rows shifted: index 1 is gone, positions now map to {0, 2, 3}.
  const uint8_t rows_after[3] = {0, 2, 3};
  ui.set_row_map(rows_after, 3);
  CHECK(!ui.has_pending_release());  // stale staging dropped, never retargeted
  CHECK(ui.consume_confirmed_release() == tpms::kNoRegistryIndex);

  // And when the staged INDEX survives at a new position, confirm frees
  // THAT index (not the stale position): {0,1,2} -> {2,1,0} keeps index 1
  // at position 1 here, so use {0,1,2} -> {0,2,1}: index 1 moves to
  // position 2 while position 1 now holds index 2.
  UiController ui2;
  const uint8_t before2[3] = {7, 8, 9};  // positions differ from indices
  ui2.set_row_map(before2, 3);
  CHECK(ui2.stage_release(1, 3));  // stage INDEX 8 at position 1
  const uint8_t after2[3] = {7, 9, 8};
  ui2.set_row_map(after2, 3);
  CHECK(ui2.has_pending_release());
  CHECK(ui2.pending_release() == 2);       // banner follows the index
  ui2.key(UiKey::enter, 3);                // confirm
  CHECK(ui2.consume_confirmed_release() == 8);  // the staged INDEX, not position
  return true;
}
