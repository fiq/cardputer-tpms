// TPMS manual wheel assignment — frozen contract (TPMS-003).
//
// A binding between a wheel position and a sensor slot exists ONLY because
// an operator staged it and confirmed it. There is deliberately no input
// from signal strength, rotation or sighting order in this model: RSSI is a
// candidate hint at the presentation layer, never an identity proof.
//
// Pure C++17, no heap, bounded state: the undo history is exactly one level
// (the last confirmed change), which keeps the model small and predictable.
#pragma once

#include <cstdint>

#include "tpms/protocol.h"

namespace tpms {

class SensorSlot;  // frozen contract in state.h; pointer-only use here

// Wheel positions. `unassigned` is the absence of a binding.
enum class Wheel : uint8_t {
  unassigned = 0,
  front_left,
  front_right,
  rear_left,
  rear_right,
};

constexpr uint8_t kWheelCount = 4;
constexpr uint8_t kNoSlot = 0xFF;

// Short explicit wheel word ("FL", "FR", "RL", "RR"; "--" unassigned).
const char* wheel_name(Wheel wheel);

// Parse a wheel word, case-insensitive. Returns Wheel::unassigned on no
// match (including nullptr).
Wheel wheel_from_name(const char* name);

// Manual wheel-to-slot assignment with stage/confirm/cancel/undo semantics.
// Every committed change snapshots the previous mapping for exactly one
// undo; a second undo without a newer commit returns false.
class WheelAssignment {
 public:
  WheelAssignment();

  // Stage an explicit binding. Refuses invalid wheels or slot indices and
  // leaves all committed state unchanged until confirm().
  bool stage(Wheel wheel, uint8_t slot_index);

  // Stage clearing every binding (operator "wheels clear" + confirm).
  // Refuses when nothing is bound.
  bool stage_clear();

  bool has_pending() const;
  Wheel pending_wheel() const;   // valid when pending is a binding
  uint8_t pending_slot() const;   // valid when pending is a binding
  bool pending_is_clear() const;  // pending is a clear-all

  // Apply the staged change atomically and snapshot the previous mapping.
  // Returns false when nothing is staged.
  bool confirm();

  // Drop the staged change without touching committed state.
  void cancel();

  // Revert the last confirmed change. Returns false when there is nothing
  // to undo. Does not touch a staged change.
  bool undo();

  // Clear every binding immediately (device reset path); NOT undoable and
  // NOT staged. Intended for boot, not for operator flow.
  void reset();

  Wheel wheel_of(uint8_t slot_index) const;  // unassigned when not bound
  bool slot_assigned(uint8_t slot_index) const;
  uint8_t slot_of(Wheel wheel) const;        // kNoSlot when unbound
  uint8_t assigned_count() const;

 private:
  void snapshot_for_undo();

  // slot_of_wheel_ is indexed by wheel ordinal (wheel_index()); 0xFF = free.
  uint8_t slot_of_wheel_[kWheelCount];
  bool has_pending_;
  bool pending_is_clear_;
  Wheel pending_wheel_;
  uint8_t pending_slot_;
  bool has_undo_;
  uint8_t undo_slot_of_wheel_[kWheelCount];
};

// Ordinal of a real wheel (0..kWheelCount-1); kNoSlot for unassigned.
uint8_t wheel_index(Wheel wheel);

// The sensor slot shown in grid quadrant `quadrant` (0=FL,1=FR,2=RL,3=RR):
// its bound slot when the wheel is assigned, else the next slot not bound
// to any wheel and not claimed by an earlier quadrant (candidate order is
// deterministic slot order, never signal strength). kNoSlot when no sensor
// fills the quadrant. One definition shared by the display composer and
// the input controller so both agree on what "this quadrant" means.
uint8_t quadrant_slot(uint8_t quadrant, const WheelAssignment& wheels,
                     uint8_t slot_count);

// Candidate-slot displacement policy (supervisor blocker fix): which slot
// should make room for a newly heard sensor when all four are taken.
// NEVER evicts a wheel-bound slot. Among unbound slots, chooses the one
// not heard for the longest, and only when it has been quiet for at least
// `quiet_ms` — a nearby chatterbox cannot evict a live candidate. Returns
// kNoSlot when nothing may be displaced (the caller counts the sensor as
// extra rather than tracking it). Signal strength is deliberately not an
// input: a displacement is never an identity claim.
uint8_t choose_displacement_slot(const SensorSlot* const* slots,
                                 uint8_t slot_count,
                                 const WheelAssignment& wheels,
                                 uint32_t now_ms, uint32_t quiet_ms);

}  // namespace tpms
