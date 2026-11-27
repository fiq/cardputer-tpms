// TPMS manual wheel assignment — implementation of the wheels.h contract.
#include "tpms/wheels.h"

#include <cctype>
#include <cstddef>
#include <cstring>

#include "tpms/state.h"

namespace tpms {
namespace {

const char* const kWheelNames[kWheelCount] = {"FL", "FR", "RL", "RR"};

}  // namespace

const char* wheel_name(Wheel wheel) {
  const uint8_t index = wheel_index(wheel);
  return index == kNoSlot ? "--" : kWheelNames[index];
}

Wheel wheel_from_name(const char* name) {
  if (name == nullptr) {
    return Wheel::unassigned;
  }
  char upper[8];
  size_t i = 0;
  for (; name[i] != '\0' && i < sizeof(upper) - 1; ++i) {
    upper[i] = static_cast<char>(std::toupper(static_cast<unsigned char>(name[i])));
  }
  upper[i] = '\0';
  for (uint8_t w = 0; w < kWheelCount; ++w) {
    if (std::strcmp(upper, kWheelNames[w]) == 0) {
      return static_cast<Wheel>(w + 1);
    }
  }
  return Wheel::unassigned;
}

uint8_t wheel_index(Wheel wheel) {
  const uint8_t raw = static_cast<uint8_t>(wheel);
  return raw >= 1 && raw <= kWheelCount ? static_cast<uint8_t>(raw - 1) : kNoSlot;
}

WheelAssignment::WheelAssignment()
    : slot_of_wheel_{}, has_pending_(false), pending_is_clear_(false),
      pending_wheel_(Wheel::unassigned), pending_slot_(kNoSlot),
      has_undo_(false), undo_slot_of_wheel_{} {
  reset();
}

bool WheelAssignment::stage(Wheel wheel, uint8_t slot_index) {
  const uint8_t wi = wheel_index(wheel);
  if (wi == kNoSlot || slot_index >= kWheelCount) {
    return false;
  }
  has_pending_ = true;
  pending_is_clear_ = false;
  pending_wheel_ = wheel;
  pending_slot_ = slot_index;
  return true;
}

bool WheelAssignment::stage_clear() {
  if (assigned_count() == 0) {
    return false;
  }
  has_pending_ = true;
  pending_is_clear_ = true;
  pending_wheel_ = Wheel::unassigned;
  pending_slot_ = kNoSlot;
  return true;
}

bool WheelAssignment::has_pending() const { return has_pending_; }
Wheel WheelAssignment::pending_wheel() const { return pending_wheel_; }
uint8_t WheelAssignment::pending_slot() const { return pending_slot_; }
bool WheelAssignment::pending_is_clear() const { return pending_is_clear_; }

bool WheelAssignment::confirm() {
  if (!has_pending_) {
    return false;
  }
  snapshot_for_undo();
  if (pending_is_clear_) {
    for (uint8_t w = 0; w < kWheelCount; ++w) {
      slot_of_wheel_[w] = kNoSlot;
    }
  } else {
    // Free the displaced slot (one wheel per slot) and the displaced wheel
    // (one slot per wheel), then apply the binding.
    const uint8_t wi = wheel_index(pending_wheel_);
    for (uint8_t w = 0; w < kWheelCount; ++w) {
      if (slot_of_wheel_[w] == pending_slot_) {
        slot_of_wheel_[w] = kNoSlot;
      }
    }
    slot_of_wheel_[wi] = pending_slot_;
  }
  has_pending_ = false;
  pending_is_clear_ = false;
  pending_wheel_ = Wheel::unassigned;
  pending_slot_ = kNoSlot;
  return true;
}

void WheelAssignment::cancel() {
  has_pending_ = false;
  pending_is_clear_ = false;
  pending_wheel_ = Wheel::unassigned;
  pending_slot_ = kNoSlot;
}

bool WheelAssignment::undo() {
  if (!has_undo_) {
    return false;
  }
  for (uint8_t w = 0; w < kWheelCount; ++w) {
    slot_of_wheel_[w] = undo_slot_of_wheel_[w];
  }
  has_undo_ = false;
  return true;
}

void WheelAssignment::reset() {
  for (uint8_t w = 0; w < kWheelCount; ++w) {
    slot_of_wheel_[w] = kNoSlot;
  }
  has_pending_ = false;
  pending_is_clear_ = false;
  pending_wheel_ = Wheel::unassigned;
  pending_slot_ = kNoSlot;
  has_undo_ = false;
  for (uint8_t w = 0; w < kWheelCount; ++w) {
    undo_slot_of_wheel_[w] = kNoSlot;
  }
}

void WheelAssignment::snapshot_for_undo() {
  for (uint8_t w = 0; w < kWheelCount; ++w) {
    undo_slot_of_wheel_[w] = slot_of_wheel_[w];
  }
  has_undo_ = true;
}

Wheel WheelAssignment::wheel_of(uint8_t slot_index) const {
  for (uint8_t w = 0; w < kWheelCount; ++w) {
    if (slot_of_wheel_[w] == slot_index) {
      return static_cast<Wheel>(w + 1);
    }
  }
  return Wheel::unassigned;
}

bool WheelAssignment::slot_assigned(uint8_t slot_index) const {
  return wheel_of(slot_index) != Wheel::unassigned;
}

uint8_t WheelAssignment::slot_of(Wheel wheel) const {
  const uint8_t wi = wheel_index(wheel);
  return wi == kNoSlot ? kNoSlot : slot_of_wheel_[wi];
}

uint8_t WheelAssignment::assigned_count() const {
  uint8_t count = 0;
  for (uint8_t w = 0; w < kWheelCount; ++w) {
    if (slot_of_wheel_[w] != kNoSlot) {
      ++count;
    }
  }
  return count;
}

uint8_t quadrant_slot(uint8_t quadrant, const WheelAssignment& wheels,
                      uint8_t slot_count) {
  if (quadrant >= kWheelCount) {
    return kNoSlot;
  }
  const uint8_t cap = slot_count < kWheelCount ? slot_count : kWheelCount;
  const Wheel wheel_order[kWheelCount] = {
      Wheel::front_left, Wheel::front_right, Wheel::rear_left,
      Wheel::rear_right};

  // Slots already owned by a bound wheel cannot be candidates.
  bool bound_slot[kWheelCount] = {false, false, false, false};
  for (uint8_t w = 0; w < kWheelCount; ++w) {
    const uint8_t s = wheels.slot_of(static_cast<Wheel>(w + 1));
    if (s != kNoSlot && s < cap) {
      bound_slot[s] = true;
    }
  }

  // Walk quadrants in order: a bound quadrant shows its own slot; an
  // unbound quadrant takes the next slot not owned by any bound wheel.
  // Candidate order is therefore deterministic slot order, never signal.
  uint8_t next = 0;
  for (uint8_t q = 0; q < kWheelCount; ++q) {
    const uint8_t bound = wheels.slot_of(wheel_order[q]);
    if (bound != kNoSlot && bound < cap) {
      if (q == quadrant) {
        return bound;
      }
      continue;
    }
    while (next < cap && bound_slot[next]) {
      ++next;
    }
    if (next >= cap) {
      return kNoSlot;
    }
    if (q == quadrant) {
      return next;
    }
    ++next;
  }
  return kNoSlot;
}

uint8_t choose_displacement_slot(const SensorSlot* const* slots,
                                 uint8_t slot_count,
                                 const WheelAssignment& wheels,
                                 uint32_t now_ms, uint32_t quiet_ms) {
  uint8_t best = kNoSlot;
  uint32_t best_age = 0;
  for (uint8_t i = 0; i < slot_count && i < kWheelCount; ++i) {
    if (wheels.slot_assigned(i)) {
      continue;  // wheel-bound: never evicted, whatever its age
    }
    const uint32_t last = slots[i]->activity().last_seen_ms;
    const uint32_t age = now_ms >= last ? now_ms - last : 0;
    if (age < quiet_ms) {
      continue;  // still live: a neighbor cannot evict it
    }
    if (best == kNoSlot || age > best_age) {
      best = i;
      best_age = age;
    }
  }
  return best;
}

}  // namespace tpms
