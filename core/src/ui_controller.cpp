// TPMS UI input controller — implementation of the ui_controller.h
// contract (journey IA v2).
#include "tpms/ui_controller.h"

namespace tpms {

namespace {

uint8_t clamp_max(uint8_t value, uint8_t max) {
  return value > max ? max : value;
}

uint8_t max_row(uint8_t slot_count) {
  return slot_count > 0 ? static_cast<uint8_t>(slot_count - 1) : 0;
}

// 2x2 quadrant grid movement (FL FR / RL RR), no wrap.
uint8_t move_quadrant(uint8_t q, UiKey k) {
  switch (k) {
    case UiKey::left:
      return static_cast<uint8_t>(q % 2 == 1 ? q - 1 : q);
    case UiKey::right:
      return static_cast<uint8_t>(q % 2 == 0 && q + 1 < kWheelCount ? q + 1
                                                                    : q);
    case UiKey::up:
      return static_cast<uint8_t>(q >= 2 ? q - 2 : q);
    case UiKey::down:
      return static_cast<uint8_t>(q < 2 ? q + 2 : q);
    default:
      return q;
  }
}

}  // namespace

UiKey KeyEdges::feed(bool up, bool down, bool left, bool right, bool enter,
                     bool esc, bool u_key, bool c_key, bool x_key,
                     bool r_key) {
  const bool now_[kKeyCount] = {up,    down,   left,  right, enter,
                                esc,   u_key,  c_key, x_key, r_key};
  const UiKey keys[kKeyCount] = {
      UiKey::up,      UiKey::down, UiKey::left, UiKey::right,
      UiKey::enter,   UiKey::back, UiKey::undo_key, UiKey::compare_key,
      UiKey::diag_key, UiKey::release_key};
  UiKey edge = UiKey::none;
  for (uint8_t i = 0; i < kKeyCount; ++i) {
    const bool rising = now_[i] && !prev_[i];
    if (rising && edge == UiKey::none) {
      edge = keys[i];  // first new edge wins; firmware polls fast
    }
    prev_[i] = now_[i];
  }
  return edge;
}

UiController::UiController()
    : mode_(UiMode::discover), selected_(0), candidate_(0), wheel_cursor_(0),
      compare_cursor_(0), wheel_slot_(kNoSlot), pending_release_(kNoSlot),
      release_confirmed_(false), wheels_() {}

void UiController::key(UiKey k, uint8_t slot_count) {
  switch (mode_) {
    case UiMode::discover:
      handle_discover(k, slot_count);
      break;
    case UiMode::assign:
      handle_assign(k, slot_count);
      break;
    case UiMode::wheel:
      handle_wheel(k, slot_count);
      break;
    case UiMode::compare:
      handle_compare(k, slot_count);
      break;
    case UiMode::diag:
      if (k == UiKey::back || k == UiKey::compare_key) {
        mode_ = UiMode::discover;
      }
      break;
  }
}

void UiController::handle_discover(UiKey k, uint8_t slot_count) {
  switch (k) {
    case UiKey::up:
      selected_ = static_cast<uint8_t>(selected_ > 0 ? selected_ - 1 : 0);
      break;
    case UiKey::down:
      selected_ = clamp_max(static_cast<uint8_t>(selected_ + 1),
                            max_row(slot_count));
      break;
    case UiKey::enter:
      if (pending_release_ != kNoSlot) {
        release_confirmed_ = true;  // the firmware consumes the release
        break;
      }
      if (slot_count > 0 && selected_ < slot_count) {
        mode_ = UiMode::assign;
        candidate_ = selected_;
      }
      break;  // empty discover: no-op (review finding 10)
    case UiKey::back:
      pending_release_ = kNoSlot;  // esc cancels a staged release
      release_confirmed_ = false;
      break;
    case UiKey::release_key:
      // 'r' stages releasing the SELECTED slot (operator-controlled fix
      // for the four-fresh-neighbors case; a bound slot is refused).
      stage_release(selected_, slot_count);
      break;
    case UiKey::compare_key:
      mode_ = UiMode::compare;
      break;
    case UiKey::diag_key:
      mode_ = UiMode::diag;
      break;
    case UiKey::undo_key:
      wheels_.undo();
      break;
    default:
      break;
  }
}

void UiController::handle_assign(UiKey k, uint8_t slot_count) {
  switch (k) {
    case UiKey::up:
    case UiKey::down:
    case UiKey::left:
    case UiKey::right:
      wheel_cursor_ = move_quadrant(wheel_cursor_, k);
      break;
    case UiKey::enter:
      if (wheels_.has_pending()) {
        wheels_.confirm();  // second enter confirms
        compare_cursor_ = wheel_cursor_;
        mode_ = UiMode::compare;
      } else if (candidate_ < slot_count) {
        // Staging onto an occupied wheel evicts the prior binding (one
        // wheel per slot; review finding 2).
        wheels_.stage(static_cast<Wheel>(wheel_cursor_ + 1), candidate_);
      }
      break;
    case UiKey::back:
      if (wheels_.has_pending()) {
        wheels_.cancel();  // accidental inputs recover: esc drops staging
      } else {
        mode_ = UiMode::discover;
      }
      break;
    case UiKey::compare_key:
      mode_ = UiMode::compare;
      break;
    case UiKey::diag_key:
      mode_ = UiMode::diag;
      break;
    case UiKey::undo_key:
      wheels_.undo();
      break;
    default:
      break;
  }
}

void UiController::handle_wheel(UiKey k, uint8_t slot_count) {
  switch (k) {
    case UiKey::up:
      wheel_slot_ = static_cast<uint8_t>(wheel_slot_ > 0 ? wheel_slot_ - 1 : 0);
      break;
    case UiKey::down:
      wheel_slot_ = clamp_max(static_cast<uint8_t>(wheel_slot_ + 1),
                              max_row(slot_count));
      break;
    case UiKey::back:
    case UiKey::compare_key:
      mode_ = UiMode::compare;
      break;
    case UiKey::undo_key:
      wheels_.undo();
      break;
    default:
      break;
  }
}

void UiController::handle_compare(UiKey k, uint8_t slot_count) {
  switch (k) {
    case UiKey::up:
    case UiKey::down:
    case UiKey::left:
    case UiKey::right:
      compare_cursor_ = move_quadrant(compare_cursor_, k);
      break;
    case UiKey::enter: {
      const uint8_t slot = wheels_.slot_of(
          static_cast<Wheel>(compare_cursor_ + 1));
      if (slot != kNoSlot && slot < slot_count) {
        mode_ = UiMode::wheel;
        wheel_slot_ = slot;
      }
      break;  // unassigned wheel: no-op (review finding 3)
    }
    case UiKey::back:
    case UiKey::compare_key:
      mode_ = UiMode::discover;
      break;
    case UiKey::diag_key:
      mode_ = UiMode::diag;
      break;
    case UiKey::undo_key:
      wheels_.undo();
      break;
    default:
      break;
  }
}

bool UiController::console_stage(Wheel wheel, uint8_t slot, uint8_t slot_count) {
  if (slot >= slot_count) {
    return false;
  }
  return wheels_.stage(wheel, slot);
}

bool UiController::console_stage_clear() { return wheels_.stage_clear(); }

bool UiController::console_confirm() {
  if (pending_release_ != kNoSlot) {
    release_confirmed_ = true;  // the firmware consumes the release
    return true;
  }
  return wheels_.confirm();
}

void UiController::console_cancel() {
  wheels_.cancel();
  pending_release_ = kNoSlot;
  release_confirmed_ = false;
}

bool UiController::console_undo() { return wheels_.undo(); }

bool UiController::stage_release(uint8_t slot, uint8_t slot_count) {
  // Only an existing, UNBOUND slot may be released: a wheel-bound slot is
  // never evicted, whatever the operator's impatience.
  if (slot >= slot_count || slot >= kWheelCount ||
      wheels_.slot_assigned(slot)) {
    return false;
  }
  pending_release_ = slot;
  release_confirmed_ = false;
  return true;
}

bool UiController::has_pending_release() const {
  return pending_release_ != kNoSlot;
}

uint8_t UiController::pending_release() const { return pending_release_; }

uint8_t UiController::consume_confirmed_release() {
  // The SINGLE consumer: enter/confirm only set the flag, so the slot
  // number survives until the firmware applies the release (reviewer
  // finding: clearing it earlier made the release a silent no-op).
  if (pending_release_ == kNoSlot || !release_confirmed_) {
    return kNoSlot;
  }
  const uint8_t slot = pending_release_;
  pending_release_ = kNoSlot;
  release_confirmed_ = false;
  return slot;
}

void UiController::console_detail(uint8_t slot, uint8_t slot_count) {
  if (slot == kNoSlot || slot >= slot_count) {
    mode_ = UiMode::compare;
    wheel_slot_ = kNoSlot;
    return;
  }
  mode_ = UiMode::wheel;
  wheel_slot_ = slot;
}

UiMode UiController::mode() const { return mode_; }
uint8_t UiController::selected() const { return selected_; }
uint8_t UiController::candidate() const { return candidate_; }
uint8_t UiController::wheel_cursor() const { return wheel_cursor_; }
uint8_t UiController::compare_cursor() const { return compare_cursor_; }
uint8_t UiController::wheel_slot() const { return wheel_slot_; }
const WheelAssignment& UiController::wheels() const { return wheels_; }

}  // namespace tpms
