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
      compare_cursor_(0), wheel_slot_(kNoSlot), pending_release_(kNoRegistryIndex),
      release_confirmed_(false), row_count_(0), wheels_() {
  for (uint8_t i = 0; i < kRegistryMax; ++i) {
    row_indices_[i] = kNoRegistryIndex;
  }
}

void UiController::set_row_map(const uint8_t* indices, uint8_t count) {
  if (count > kRegistryMax) {
    count = kRegistryMax;
  }
  for (uint8_t i = 0; i < count; ++i) {
    row_indices_[i] = indices != nullptr ? indices[i] : kNoRegistryIndex;
  }
  row_count_ = count;
  // Clamp any cursor pointing past the (possibly shrunken) list.
  if (row_count_ == 0) {
    selected_ = 0;
    candidate_ = 0;
    wheel_slot_ = kNoRegistryIndex;
  } else {
    selected_ = selected_ >= row_count_ ? static_cast<uint8_t>(row_count_ - 1) : selected_;
    candidate_ = candidate_ >= row_count_ ? static_cast<uint8_t>(row_count_ - 1) : candidate_;
    if (wheel_slot_ != kNoRegistryIndex && wheel_slot_ >= row_count_) {
      wheel_slot_ = kNoRegistryIndex;
    }
  }
  // A staged release must survive row shifts honestly: if its registry
  // index left the list or the row became wheel-bound, drop the staging
  // instead of letting a confirm free the wrong row.
  if (pending_release_ != kNoRegistryIndex) {
    const uint8_t pos = position_of_index(pending_release_index_);
    if (pos == kNoRegistryIndex || row_is_bound(pos)) {
      pending_release_ = kNoRegistryIndex;
      pending_release_index_ = kNoRegistryIndex;
      release_confirmed_ = false;
    } else {
      pending_release_ = pos;
    }
  }
}

uint8_t UiController::row_count() const { return row_count_; }

uint8_t UiController::index_at(uint8_t position) const {
  return position < row_count_ ? row_indices_[position] : kNoRegistryIndex;
}

uint8_t UiController::position_of_index(uint8_t registry_index) const {
  for (uint8_t p = 0; p < row_count_; ++p) {
    if (row_indices_[p] == registry_index) {
      return p;
    }
  }
  return kNoRegistryIndex;
}

bool UiController::row_is_bound(uint8_t position) const {
  const uint8_t index = index_at(position);
  return index != kNoRegistryIndex && wheels_.slot_assigned(index);
}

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

void UiController::handle_discover(UiKey k, uint8_t row_count) {
  switch (k) {
    case UiKey::up:
      selected_ = static_cast<uint8_t>(selected_ > 0 ? selected_ - 1 : 0);
      break;
    case UiKey::down:
      selected_ = clamp_max(static_cast<uint8_t>(selected_ + 1),
                            max_row(row_count));
      break;
    case UiKey::enter:
      if (pending_release_ != kNoRegistryIndex) {
        release_confirmed_ = true;  // the firmware consumes the release
        break;
      }
      if (row_count > 0 && selected_ < row_count) {
        if (row_is_bound(selected_)) {
          // A bound row opens the BIG focused view; no binding changes.
          mode_ = UiMode::wheel;
          wheel_slot_ = selected_;
        } else {
          mode_ = UiMode::assign;
          candidate_ = selected_;
        }
      }
      break;  // empty discover: no-op
    case UiKey::back:
      pending_release_ = kNoRegistryIndex;  // esc cancels a staged release
      pending_release_index_ = kNoRegistryIndex;
      release_confirmed_ = false;
      break;
    case UiKey::release_key:
      // 'r' stages releasing the SELECTED registry row; a bound row is
      // refused (RC4).
      stage_release(selected_, row_count);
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

void UiController::handle_assign(UiKey k, uint8_t row_count) {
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
      } else if (candidate_ < row_count) {
        // Staging onto an occupied wheel evicts the prior binding (one
        // wheel per slot). Bindings address the REGISTRY INDEX.
        wheels_.stage(static_cast<Wheel>(wheel_cursor_ + 1),
                      index_at(candidate_));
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

void UiController::handle_wheel(UiKey k, uint8_t row_count) {
  switch (k) {
    case UiKey::up:
      wheel_slot_ = static_cast<uint8_t>(wheel_slot_ > 0 ? wheel_slot_ - 1 : 0);
      break;
    case UiKey::down:
      wheel_slot_ = clamp_max(static_cast<uint8_t>(wheel_slot_ + 1),
                              max_row(row_count));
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

void UiController::handle_compare(UiKey k, uint8_t row_count) {
  (void)row_count;  // compare navigates quadrants; bounds come from the row map
  switch (k) {
    case UiKey::up:
    case UiKey::down:
    case UiKey::left:
    case UiKey::right:
      compare_cursor_ = move_quadrant(compare_cursor_, k);
      break;
    case UiKey::enter: {
      const uint8_t index = wheels_.slot_of(
          static_cast<Wheel>(compare_cursor_ + 1));
      const uint8_t position = position_of_index(index);
      if (index != kNoSlot && position != kNoRegistryIndex) {
        mode_ = UiMode::wheel;
        wheel_slot_ = position;
      }
      break;  // unassigned wheel: no-op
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

bool UiController::console_stage(Wheel wheel, uint8_t position,
                                 uint8_t row_count) {
  if (position >= row_count || position >= row_count_) {
    return false;
  }
  const uint8_t index = index_at(position);
  if (index == kNoRegistryIndex) {
    return false;
  }
  return wheels_.stage(wheel, index);  // bindings address registry rows
}

bool UiController::apply_stored_binding(Wheel wheel, uint8_t registry_index) {
  if (registry_index >= kRegistryMax || wheels_.slot_assigned(registry_index)) {
    return false;
  }
  if (!wheels_.stage(wheel, registry_index)) {
    return false;
  }
  return wheels_.confirm();
}

bool UiController::console_stage_clear() { return wheels_.stage_clear(); }

bool UiController::console_confirm() {
  if (pending_release_ != kNoRegistryIndex) {
    if (wheels_.has_pending()) {
      // A staged binding waits: resolving a release now would silently
      // leave the binding staged. The operator resolves one at a time.
      return false;
    }
    release_confirmed_ = true;  // the firmware consumes the release
    return true;
  }
  return wheels_.confirm();
}

void UiController::console_cancel() {
  wheels_.cancel();
  pending_release_ = kNoRegistryIndex;
  pending_release_index_ = kNoRegistryIndex;
  release_confirmed_ = false;
}

bool UiController::console_undo() { return wheels_.undo(); }

bool UiController::stage_release(uint8_t position, uint8_t row_count) {
  // Only an existing, UNBOUND row may be released: a wheel-bound row is
  // never evicted, whatever the operator's impatience.
  if (position >= row_count || position >= row_count_ ||
      row_is_bound(position)) {
    return false;
  }
  const uint8_t index = index_at(position);
  if (index == kNoRegistryIndex) {
    return false;
  }
  pending_release_ = position;
  pending_release_index_ = index;  // resolved NOW: shifts cannot retarget
  release_confirmed_ = false;
  return true;
}

uint8_t UiController::pending_release_index() const {
  return pending_release_index_;
}

bool UiController::has_pending_release() const {
  return pending_release_ != kNoRegistryIndex;
}

uint8_t UiController::pending_release() const { return pending_release_; }

uint8_t UiController::consume_confirmed_release() {
  // The SINGLE consumer: enter/confirm only set the flag, so the row
  // position survives until the firmware applies the release.
  if (pending_release_ == kNoRegistryIndex || !release_confirmed_) {
    return kNoRegistryIndex;
  }
  const uint8_t index = pending_release_index_;
  pending_release_ = kNoRegistryIndex;
  pending_release_index_ = kNoRegistryIndex;
  release_confirmed_ = false;
  return index;
}

void UiController::console_detail(uint8_t position, uint8_t row_count) {
  if (position == kNoRegistryIndex || position >= row_count ||
      position >= row_count_) {
    mode_ = UiMode::compare;
    wheel_slot_ = kNoRegistryIndex;
    return;
  }
  mode_ = UiMode::wheel;
  wheel_slot_ = position;
}

UiMode UiController::mode() const { return mode_; }
uint8_t UiController::selected() const { return selected_; }
uint8_t UiController::candidate() const { return candidate_; }
uint8_t UiController::wheel_cursor() const { return wheel_cursor_; }
uint8_t UiController::compare_cursor() const { return compare_cursor_; }
uint8_t UiController::wheel_slot() const { return wheel_slot_; }
const WheelAssignment& UiController::wheels() const { return wheels_; }

}  // namespace tpms
