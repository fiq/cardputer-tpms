// TPMS UI input controller — frozen contract (TPMS-003).
//
// Keyboard-first navigation and wheel assignment as a pure state machine:
// key events in, view state out. The Cardputer keyboard adapter and the
// serial console both drive this controller, so the full interaction —
// including accidental inputs — is host-testable without hardware.
//
// What this controller can never do: touch the radio. It has no transport
// input or output of any kind; its entire effect on the world is the
// WheelAssignment it owns. Diagnostics stay behind their own gate.
#pragma once

#include <cstdint>

#include "tpms/wheels.h"

namespace tpms {

// Normalised key events. The keyboard adapter maps physical keys to these;
// unknown or accidental physical keys map to `none` and change nothing.
enum class UiKey : uint8_t {
  none = 0,
  up,
  down,
  left,
  right,
  enter,       // select / stage / confirm
  back,        // cancel / return
  assign_key,  // 'a': begin assignment for the cursor quadrant
  undo_key,    // 'u': undo the last confirmed change
};

enum class UiMode : uint8_t { grid, assign, detail };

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
  void console_detail(uint8_t slot, uint8_t slot_count);  // kNoSlot = grid

  UiMode mode() const;
  uint8_t cursor() const;            // grid quadrant (wheel ordinal)
  uint8_t candidate_row() const;     // assign-mode selected slot
  uint8_t detail_slot() const;        // kNoSlot when not in detail
  const WheelAssignment& wheels() const;

 private:
  void enter_grid(UiKey k, uint8_t slot_count);
  void enter_assign(UiKey k, uint8_t slot_count);
  void enter_detail(UiKey k, uint8_t slot_count);

  UiMode mode_;
  uint8_t cursor_;       // quadrant 0..3
  uint8_t candidate_;    // slot row in assign mode
  uint8_t detail_slot_;
  WheelAssignment wheels_;
};

}  // namespace tpms
