// Acceptance tests K1-K11 for ui_controller.h: keyboard-first navigation
// and assignment driven as pure input sequences (TPMS-003). Includes
// accidental-input recovery and the single-binding invariant. The
// controller has no transport surface at all, so no key sequence can reach
// the radio — the diag path stays behind its own gate by construction.
#include "harness.h"
#include "tpms/ui_controller.h"
#include "tpms/wheels.h"

namespace {

using tpms::UiController;
using tpms::UiKey;
using tpms::UiMode;
using tpms::Wheel;

// Every bound slot has exactly one wheel and vice versa (no duplicates).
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

TEST_CASE("host/ui_boot_is_grid_cursor_fl_no_pending", ui_boot_state) {
  // K1: the controller starts on the grid, cursor on FL, nothing staged.
  UiController ui;
  CHECK(ui.mode() == UiMode::grid);
  CHECK(ui.cursor() == 0);
  CHECK(!ui.wheels().has_pending());
  CHECK(ui.wheels().assigned_count() == 0);
  CHECK(ui.detail_slot() == tpms::kNoSlot);
  return true;
}

TEST_CASE("host/ui_arrows_move_cursor_clamped", ui_cursor_moves) {
  // K2: arrows move the quadrant cursor without wrapping.
  UiController ui;
  ui.key(UiKey::right, 0);
  CHECK(ui.cursor() == 1);
  ui.key(UiKey::down, 0);
  CHECK(ui.cursor() == 3);
  ui.key(UiKey::down, 0);  // no wrap past the last row
  CHECK(ui.cursor() == 3);
  ui.key(UiKey::right, 0);  // no wrap past the last column
  CHECK(ui.cursor() == 3);
  ui.key(UiKey::left, 0);
  CHECK(ui.cursor() == 2);
  ui.key(UiKey::up, 0);
  CHECK(ui.cursor() == 0);
  ui.key(UiKey::up, 0);  // no wrap above the first row
  CHECK(ui.cursor() == 0);
  ui.key(UiKey::left, 0);  // no wrap before the first column
  CHECK(ui.cursor() == 0);
  return true;
}

TEST_CASE("host/ui_assign_mode_navigation_and_cancel", ui_assign_nav) {
  // K3: 'a' enters assign mode; up/down move the candidate row clamped to
  // the sensors that exist; esc returns to the grid with nothing staged.
  UiController ui;
  ui.key(UiKey::right, 0);
  ui.key(UiKey::assign_key, 3);
  CHECK(ui.mode() == UiMode::assign);
  CHECK(ui.candidate_row() == 1);  // FR is unbound: quadrant shows S1
  ui.key(UiKey::down, 3);
  CHECK(ui.candidate_row() == 2);
  ui.key(UiKey::down, 3);
  CHECK(ui.candidate_row() == 2);  // clamped to slot_count-1
  ui.key(UiKey::up, 3);
  ui.key(UiKey::up, 3);
  ui.key(UiKey::up, 3);
  CHECK(ui.candidate_row() == 0);  // clamped at 0
  ui.key(UiKey::back, 3);
  CHECK(ui.mode() == UiMode::grid);
  CHECK(!ui.wheels().has_pending());
  CHECK(ui.wheels().assigned_count() == 0);
  return true;
}

TEST_CASE("host/ui_full_assign_sequence_two_enters", ui_assign_sequence) {
  // K4: a, enter, enter stages then confirms a binding.
  UiController ui;
  ui.key(UiKey::assign_key, 2);
  CHECK(ui.mode() == UiMode::assign);
  ui.key(UiKey::enter, 2);  // stage FL = S0
  CHECK(ui.wheels().has_pending());
  CHECK(ui.wheels().pending_wheel() == Wheel::front_left);
  CHECK(ui.wheels().pending_slot() == 0);
  CHECK(ui.wheels().assigned_count() == 0);  // staged only
  ui.key(UiKey::enter, 2);  // confirm
  CHECK(!ui.wheels().has_pending());
  CHECK(ui.wheels().assigned_count() == 1);
  CHECK(ui.wheels().wheel_of(0) == Wheel::front_left);
  CHECK(single_binding_invariant(ui));
  return true;
}

TEST_CASE("host/ui_esc_cancels_staged_binding", ui_esc_cancels) {
  // K6 (accidental input): esc after staging drops the change entirely.
  UiController ui;
  ui.key(UiKey::assign_key, 2);
  ui.key(UiKey::enter, 2);   // stage
  ui.key(UiKey::back, 2);    // esc: cancel, not undo
  CHECK(ui.mode() == UiMode::assign);  // stays to retry
  CHECK(!ui.wheels().has_pending());
  CHECK(ui.wheels().assigned_count() == 0);
  return true;
}

TEST_CASE("host/ui_undo_reverts_confirmed_binding", ui_undo_reverts) {
  // K7: 'u' undoes the last confirmed change from any mode.
  UiController ui;
  ui.key(UiKey::assign_key, 2);
  ui.key(UiKey::enter, 2);
  ui.key(UiKey::enter, 2);  // confirmed
  CHECK(ui.wheels().assigned_count() == 1);

  ui.key(UiKey::back, 2);    // esc: back to grid
  CHECK(ui.mode() == UiMode::grid);
  ui.key(UiKey::undo_key, 2);
  CHECK(ui.wheels().assigned_count() == 0);
  CHECK(ui.wheels().wheel_of(0) == Wheel::unassigned);
  CHECK(single_binding_invariant(ui));
  return true;
}

TEST_CASE("host/ui_enter_opens_detail_of_quadrant_sensor", ui_detail_open) {
  // K8: enter on a bound quadrant opens the detail view of its slot;
  // up/down cycle slots; esc returns to the grid.
  UiController ui;
  ui.key(UiKey::assign_key, 2);
  ui.key(UiKey::enter, 2);
  ui.key(UiKey::enter, 2);  // FL = S0 bound
  ui.key(UiKey::back, 2);
  ui.key(UiKey::enter, 2);  // enter on FL quadrant
  CHECK(ui.mode() == UiMode::detail);
  CHECK(ui.detail_slot() == 0);
  ui.key(UiKey::down, 2);
  CHECK(ui.detail_slot() == 1);
  ui.key(UiKey::down, 2);
  CHECK(ui.detail_slot() == 1);  // clamped
  ui.key(UiKey::back, 2);
  CHECK(ui.mode() == UiMode::grid);
  return true;
}

TEST_CASE("host/ui_enter_on_unbound_quadrant_details_candidate",
          ui_detail_unbound) {
  // K9: enter on an unbound quadrant opens the sensor shown there (the
  // next unbound slot in order, never signal-sorted).
  UiController ui;
  ui.key(UiKey::right, 2);        // cursor FR (unbound)
  ui.key(UiKey::enter, 2);
  CHECK(ui.mode() == UiMode::detail);
  CHECK(ui.detail_slot() == 1);   // S1: second unbound slot in order
  return true;
}

TEST_CASE("host/ui_console_and_keyboard_share_semantics", ui_console_parity) {
  // K10: the console entry points drive the same state machine.
  UiController ui;
  CHECK(ui.console_stage(Wheel::rear_right, 1, 2));
  CHECK(ui.wheels().has_pending());
  CHECK(!ui.console_stage(Wheel::rear_right, 5, 2));  // out of range
  CHECK(ui.console_confirm());
  CHECK(ui.wheels().assigned_count() == 1);
  CHECK(ui.wheels().wheel_of(1) == Wheel::rear_right);

  ui.console_detail(1, 2);
  CHECK(ui.mode() == UiMode::detail);
  CHECK(ui.detail_slot() == 1);
  ui.console_detail(tpms::kNoSlot, 2);
  CHECK(ui.mode() == UiMode::grid);

  CHECK(ui.console_undo());
  CHECK(ui.wheels().assigned_count() == 0);
  return true;
}

TEST_CASE("host/ui_accidental_keys_change_nothing", ui_accidental) {
  // K5 (accidental inputs): unknown keys map to `none` and leave state
  // untouched; a chaotic sequence keeps the single-binding invariant and
  // never advances past the view layer.
  UiController ui;
  const UiKey chaos[] = {
      UiKey::none, UiKey::none, UiKey::left, UiKey::up, UiKey::none,
      UiKey::assign_key, UiKey::none, UiKey::down, UiKey::up,
      UiKey::back,  // esc without staging: back to grid
      UiKey::none, UiKey::enter,  // grid: opens detail (a view change only)
      UiKey::none, UiKey::left, UiKey::right, UiKey::back,
      UiKey::undo_key,  // nothing to undo: no-op
      UiKey::none,
  };
  for (UiKey k : chaos) {
    ui.key(k, 2);
    CHECK(single_binding_invariant(ui));
  }
  CHECK(ui.mode() == UiMode::grid);
  CHECK(ui.wheels().assigned_count() == 0);
  CHECK(!ui.wheels().has_pending());

  // Staging from the console then pressing random keys never confirms.
  UiController ui2;
  CHECK(ui2.console_stage(Wheel::front_left, 0, 2));
  ui2.key(UiKey::none, 2);
  ui2.key(UiKey::down, 2);
  ui2.key(UiKey::left, 2);
  CHECK(ui2.wheels().has_pending());     // still only staged
  CHECK(ui2.wheels().assigned_count() == 0);
  return true;
}

TEST_CASE("host/ui_quadrant_slot_order", ui_quadrant_slot) {
  // Quadrant-to-sensor mapping: bound wheels own their slot; unbound
  // quadrants show unbound sensors in slot order (never signal-sorted).
  tpms::WheelAssignment wheels;
  CHECK(tpms::quadrant_slot(0, wheels, 3) == 0);
  CHECK(tpms::quadrant_slot(1, wheels, 3) == 1);
  CHECK(tpms::quadrant_slot(2, wheels, 3) == 2);
  CHECK(tpms::quadrant_slot(3, wheels, 3) == tpms::kNoSlot);

  CHECK(wheels.stage(Wheel::rear_left, 1));
  CHECK(wheels.confirm());
  // RL bound to S1: FL shows S0, FR shows S2, RL shows S1, RR none.
  CHECK(tpms::quadrant_slot(0, wheels, 3) == 0);
  CHECK(tpms::quadrant_slot(1, wheels, 3) == 2);
  CHECK(tpms::quadrant_slot(2, wheels, 3) == 1);
  CHECK(tpms::quadrant_slot(3, wheels, 3) == tpms::kNoSlot);
  return true;
}

}  // namespace
