// TPMS UI input controller — implementation of the ui_controller.h contract.
#include "tpms/ui_controller.h"

namespace tpms {

namespace {

uint8_t clamp_max(uint8_t value, uint8_t max) {
  return value > max ? max : value;
}

}  // namespace

UiController::UiController()
    : mode_(UiMode::grid), cursor_(0), candidate_(0),
      detail_slot_(kNoSlot), wheels_() {}

void UiController::key(UiKey k, uint8_t slot_count) {
  switch (mode_) {
    case UiMode::grid:
      enter_grid(k, slot_count);
      break;
    case UiMode::assign:
      enter_assign(k, slot_count);
      break;
    case UiMode::detail:
      enter_detail(k, slot_count);
      break;
  }
}

void UiController::enter_grid(UiKey k, uint8_t slot_count) {
  switch (k) {
    case UiKey::left:
      cursor_ = static_cast<uint8_t>(cursor_ % 2 == 1 ? cursor_ - 1 : cursor_);
      break;
    case UiKey::right:
      if (cursor_ % 2 == 0 && cursor_ + 1 < kWheelCount) {
        cursor_ = static_cast<uint8_t>(cursor_ + 1);
      }
      break;
    case UiKey::up:
      if (cursor_ >= 2) {
        cursor_ = static_cast<uint8_t>(cursor_ - 2);
      }
      break;
    case UiKey::down:
      if (cursor_ < 2) {
        cursor_ = static_cast<uint8_t>(cursor_ + 2);
      }
      break;
    case UiKey::enter: {
      const uint8_t slot = quadrant_slot(cursor_, wheels_, slot_count);
      if (slot != kNoSlot) {
        mode_ = UiMode::detail;
        detail_slot_ = slot;
      }
      break;
    }
    case UiKey::assign_key:
      mode_ = UiMode::assign;
      candidate_ = quadrant_slot(cursor_, wheels_, slot_count);
      if (candidate_ == kNoSlot) {
        candidate_ = 0;
      }
      break;
    case UiKey::undo_key:
      wheels_.undo();
      break;
    case UiKey::back:
    case UiKey::none:
      break;
  }
}

void UiController::enter_assign(UiKey k, uint8_t slot_count) {
  const uint8_t max_row = slot_count > 0 ? static_cast<uint8_t>(slot_count - 1) : 0;
  switch (k) {
    case UiKey::up:
      candidate_ = static_cast<uint8_t>(candidate_ > 0 ? candidate_ - 1 : 0);
      break;
    case UiKey::down:
      candidate_ = clamp_max(static_cast<uint8_t>(candidate_ + 1), max_row);
      break;
    case UiKey::enter:
      if (wheels_.has_pending()) {
        wheels_.confirm();  // stage then confirm: two enters
      } else if (slot_count > 0 && candidate_ < slot_count) {
        wheels_.stage(static_cast<Wheel>(cursor_ + 1), candidate_);
      }
      break;
    case UiKey::back:
      if (wheels_.has_pending()) {
        wheels_.cancel();  // accidental inputs recover: esc drops staging
      } else {
        mode_ = UiMode::grid;
      }
      break;
    case UiKey::undo_key:
      wheels_.undo();
      break;
    case UiKey::left:
    case UiKey::right:
    case UiKey::none:
    case UiKey::assign_key:
      break;
  }
}

void UiController::enter_detail(UiKey k, uint8_t slot_count) {
  const uint8_t max_row = slot_count > 0 ? static_cast<uint8_t>(slot_count - 1) : 0;
  switch (k) {
    case UiKey::up:
      detail_slot_ = static_cast<uint8_t>(detail_slot_ > 0 ? detail_slot_ - 1 : 0);
      break;
    case UiKey::down:
      detail_slot_ = clamp_max(static_cast<uint8_t>(detail_slot_ + 1), max_row);
      break;
    case UiKey::back:
      mode_ = UiMode::grid;
      break;
    case UiKey::undo_key:
      wheels_.undo();
      break;
    case UiKey::enter:
    case UiKey::left:
    case UiKey::right:
    case UiKey::assign_key:
    case UiKey::none:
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

bool UiController::console_confirm() { return wheels_.confirm(); }

void UiController::console_cancel() { wheels_.cancel(); }

bool UiController::console_undo() { return wheels_.undo(); }

void UiController::console_detail(uint8_t slot, uint8_t slot_count) {
  if (slot == kNoSlot || slot >= slot_count) {
    mode_ = UiMode::grid;
    detail_slot_ = kNoSlot;
    return;
  }
  mode_ = UiMode::detail;
  detail_slot_ = slot;
}

UiMode UiController::mode() const { return mode_; }
uint8_t UiController::cursor() const { return cursor_; }
uint8_t UiController::candidate_row() const { return candidate_; }
uint8_t UiController::detail_slot() const { return detail_slot_; }
const WheelAssignment& UiController::wheels() const { return wheels_; }

}  // namespace tpms
