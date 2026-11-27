// Cardputer display UI — TPMS-002, compile-gated (TPMS_ENABLE_DISPLAY).
//
// Smallest useful surface justified by evidence: the four-slot grid from
// docs/product/ui-information-architecture.md showing, per slot, freshness,
// battery voltage (only when a frame carried it — "unavailable" otherwise,
// never zero) and the verified activity counters. Slots are placeholder
// pseudonyms, not wheel positions.
//
// IMPLEMENTED; compile-verified only in the cardputer-ui environment;
// PHYSICALLY UNVERIFIED (no display has shown a live frame in this project).
// UI-gate context (ADR-002) is unchanged: no live voltage claim is made.
#pragma once

#if TPMS_ENABLE_DISPLAY

#include <cstdint>

#include "tpms/state.h"

namespace tpms {

// Initialise the display (call from setup()).
void display_begin();

// Render the given slots (assigned_count of them) at the given time.
void display_render(const SensorSlot* const* slots, uint8_t assigned_count,
                    uint32_t now_ms);

}  // namespace tpms

#endif  // TPMS_ENABLE_DISPLAY
