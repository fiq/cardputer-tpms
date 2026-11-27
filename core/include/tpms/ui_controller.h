// TPMS UI input controller — frozen contract (TPMS-003, journey IA v2).
//
// Keyboard-first navigation and wheel assignment as a pure state machine:
// key events in, view state out. The Cardputer keyboard adapter (via the
// KeyEdges debouncer below) and the serial console both drive this
// controller, so the full interaction — including accidental inputs — is
// host-testable without hardware.
//
// What this controller can never do: touch the radio. It has no transport
// input or output of any kind; its entire effect on the world is the
// WheelAssignment it owns. Diagnostics stay behind their own gate.
#pragma once

#include <cstdint>

#include "tpms/wheels.h"

namespace tpms {

// Normalised key events. Unknown or accidental physical keys map to `none`
// and change nothing. Arrows are cursor-only in every mode; paging uses
// the dedicated compare_key and diag_key (review finding 1).
enum class UiKey : uint8_t {
  none = 0,
  up,
  down,
  left,
  right,
  enter,        // select / stage / confirm
  back,        // cancel / return
  undo_key,    // 'u': undo the last confirmed change
  compare_key, // 'c': page to COMPARE / back to DISCOVER
  diag_key,    // 'x': page to DIAG
  release_key, // 'r': stage releasing the selected candidate slot
};

enum class UiMode : uint8_t { discover, assign, wheel, compare, diag };

// Rising-edge debouncer for level-based key state (review finding 4).
// The Cardputer SDK reports held keys; a held enter must NOT stage and
// confirm in one hold. feed() returns the first new edge since the
// previous call, or UiKey::none.
class KeyEdges {
 public:
  UiKey feed(bool up, bool down, bool left, bool right, bool enter, bool esc,
             bool u_key, bool c_key, bool x_key, bool r_key);

 private:
  static constexpr uint8_t kKeyCount = 10;
  bool prev_[kKeyCount] = {false, false, false, false, false,
                           false, false, false, false, false};
};

class UiController {
 public:
  UiController();

  // One key event. `slot_count` is the number of sensor slots that exist
  // right now; navigation clamps to it so a row can never point at a
  // sensor that was never seen.
  void key(UiKey k, uint8_t slot_count);

  // Serial-console entry points with semantics identical to the keys, so
  // the secondary surface cannot drift from the primary one.
  bool console_stage(Wheel wheel, uint8_t slot, uint8_t slot_count);
  bool console_stage_clear();
  bool console_confirm();
  void console_cancel();
  bool console_undo();
  void console_detail(uint8_t slot, uint8_t slot_count);  // kNoSlot = compare

  // Operator-controlled slot release (supervisor fix for the residual
  // starvation case): the operator may free an UNBOUND candidate slot so
  // a newly heard sensor can enter. Staged and confirmed like a binding;
  // a wheel-bound slot is never releaseable. The firmware applies the
  // confirmed release by consuming it.
  bool stage_release(uint8_t slot, uint8_t slot_count);
  bool has_pending_release() const;
  uint8_t pending_release() const;          // kNoSlot when none
  uint8_t consume_confirmed_release();      // kNoSlot when none pending

  UiMode mode() const;
  uint8_t selected() const;        // discover row (slot)
  uint8_t candidate() const;       // assign candidate (slot)
  uint8_t wheel_cursor() const;     // assign wheel cursor (quadrant)
  uint8_t compare_cursor() const;   // compare wheel cursor (quadrant)
  uint8_t wheel_slot() const;        // wheel view slot; kNoSlot when none
  const WheelAssignment& wheels() const;

 private:
  void handle_discover(UiKey k, uint8_t slot_count);
  void handle_assign(UiKey k, uint8_t slot_count);
  void handle_wheel(UiKey k, uint8_t slot_count);
  void handle_compare(UiKey k, uint8_t slot_count);

  UiMode mode_;
  uint8_t selected_;       // discover row
  uint8_t candidate_;     // assign candidate slot
  uint8_t wheel_cursor_;   // assign wheel quadrant
  uint8_t compare_cursor_; // compare wheel quadrant
  uint8_t wheel_slot_;     // wheel view slot
  uint8_t pending_release_;  // staged slot release; kNoSlot when none
  bool release_confirmed_;   // set by enter/confirm; consumed by firmware
  WheelAssignment wheels_;
};

}  // namespace tpms
