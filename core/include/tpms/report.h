// TPMS serial reporter — frozen contract (T1).
//
// One self-describing line per slot: value, unit, source, age, freshness and
// the word "unavailable" for any field the frame did not carry. Never a
// fabricated number.
#pragma once

#include <cstddef>

#include "tpms/state.h"

namespace tpms {

// Render one slot line into buf (cap bytes, always NUL-terminated). Returns
// the length written. Example output:
//   slot=0 state=fresh age=1234ms pressure=290.0kPa temperature=22.0C
//   battery=3.050V source=advertisement rssi=-62
//   ... state=missing ... pressure=unavailable temperature=unavailable
//   battery=unavailable ...
size_t format_slot_line(const SensorSlot& slot, uint32_t now_ms, char* buf,
                        size_t cap);

// Render the activity/counters line for diagnostics:
//   slot=0 activity adverts=120 sleep=118 awake=2 rejected=0
//   first_seen=0ms ago last_seen=1ms ago awake_window=3s
size_t format_activity_line(const SensorSlot& slot, uint32_t now_ms, char* buf,
                            size_t cap);

}  // namespace tpms
