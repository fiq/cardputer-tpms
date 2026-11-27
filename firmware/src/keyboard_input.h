// Cardputer keyboard input — TPMS-003, compile-gated (TPMS_ENABLE_DISPLAY).
//
// Thin adapter over the OFFICIAL M5Cardputer SDK keyboard (MIT): the SDK's
// Keyboard_Class::begin() selects the TCA8418 I2C reader on Cardputer-Adv
// (the Mesh Kit's keyboard controller) and the GPIO-matrix reader on the
// original Cardputer, based on M5 board detection. This adapter maps the
// SDK's level-based KeysState onto core UiKey events through the
// host-tested KeyEdges debouncer, so a held key can never auto-repeat
// (a held enter cannot stage and confirm in one hold).
//
// PHYSICALLY UNVERIFIED: compile-tested only. Board detection on the
// generic devkitc-1 build target is an open unknown (recorded in
// PROJECT_PROFILE and on the DIAG screen); no readiness claim is made.
#pragma once

#if TPMS_ENABLE_DISPLAY

#include <cstddef>

#include "tpms/ui_controller.h"

namespace tpms {

// Poll the keyboard; write at most `max` key events and return how many.
// Returns 0 when no NEW key press happened. The keyboard is brought up by
// display_begin() (one M5Cardputer.begin() owns panel + keyboard).
size_t keyboard_poll(UiKey* out, size_t max);

}  // namespace tpms

#endif  // TPMS_ENABLE_DISPLAY
