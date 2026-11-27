// Cardputer display UI — TPMS-003, compile-gated (TPMS_ENABLE_DISPLAY).
//
// A thin executor: the layout itself is composed by the pure core
// (tpms/display.h) so the device renderer, the host preview tool and the
// mockup page render the exact same draw-op list. Repaint is diff-based —
// only changed ops are erased and redrawn — which keeps flicker low
// without a full-frame buffer.
//
// The panel AND keyboard are brought up by one M5Cardputer.begin() (the
// official SDK): it selects the TCA8418 keyboard reader on Cardputer-Adv
// and the GPIO-matrix reader on the original Cardputer via board
// detection. BOARD DETECTION IS UNVERIFIED on the generic devkitc-1
// build target — the DIAG screen and the serial log say so honestly.
//
// RENDER ASSUMPTION (documented for the browser preview): M5GFX
// setCursor(x, y) positions the glyph cell TOP-left with a 6x8 px cell at
// size 1; a browser canvas fillText y is the BASELINE, so the preview
// approximates with baseline = y + 0.8 * font_px. Both draw the same
// draw-op list.
//
// IMPLEMENTED; compile-verified only in the cardputer-ui/cardputer-diag
// environments; PHYSICALLY UNVERIFIED. UI-gate context (ADR-002) is
// unchanged: no live voltage claim is made.
#pragma once

#if TPMS_ENABLE_DISPLAY

#include "tpms/display.h"

namespace tpms {

// Initialise the panel and keyboard: landscape, full brightness for
// outdoor use (call from setup()).
void display_begin();

// True when the M5 board was detected as a Cardputer variant (the
// keyboard reader may be absent otherwise; unverified either way).
bool keyboard_board_detected();

// Paint a composed draw list with minimal flicker: unchanged ops are left
// untouched; changed ops are erased (old and new bounds) and redrawn.
void display_render(const DrawList& list);

}  // namespace tpms

#endif  // TPMS_ENABLE_DISPLAY
