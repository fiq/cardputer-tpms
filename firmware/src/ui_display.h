// Cardputer display UI — TPMS-003, compile-gated (TPMS_ENABLE_DISPLAY).
//
// A thin executor: the layout itself is composed by the pure core
// (tpms/display.h) so the device renderer and the host preview render the
// exact same draw-op list. Repaint is diff-based — only changed ops are
// erased and redrawn — which keeps flicker low without a full-frame buffer.
//
// IMPLEMENTED; compile-verified only in the cardputer-ui/cardputer-diag
// environments; PHYSICALLY UNVERIFIED (no display has shown a live frame in
// this project). UI-gate context (ADR-002) is unchanged: no live voltage
// claim is made.
#pragma once

#if TPMS_ENABLE_DISPLAY

#include "tpms/display.h"

namespace tpms {

// Initialise the display: landscape, full brightness for outdoor use
// (call from setup()).
void display_begin();

// Paint a composed draw list with minimal flicker: unchanged ops are left
// untouched; changed ops are erased (old and new bounds) and redrawn.
void display_render(const DrawList& list);

}  // namespace tpms

#endif  // TPMS_ENABLE_DISPLAY
