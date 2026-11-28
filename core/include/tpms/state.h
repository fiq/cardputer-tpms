// TPMS sensor state — frozen contract (T1).
//
// Distinguishes "heard" (any frame, including sleep) from "measured" (an awake
// reading), so freshness is never implied by a repeating sleep frame.
#pragma once

#include <cstdint>

#include "tpms/protocol.h"

namespace tpms {

enum class Freshness : uint8_t {
  fresh,    // a measurement inside the window
  stale,    // a measurement exists, older than the window
  missing,  // no measurement was ever produced (sleep-only or silent)
};

struct SlotConfig {
  uint32_t fresh_window_ms = 600000;  // 10 minutes
};

// Per-unit activity accounting: the evidence needed to judge whether the
// passive advertisement path can deliver measurements at all (DOM-001).
struct ActivityCounters {
  uint32_t advertisement_count;  // every retained Tesla frame
  uint32_t sleep_count;          // frames decoded as asleep
  uint32_t awake_count;          // frames decoded as awake
  uint32_t rejected_count;       // frames rejected by decode
  uint32_t first_seen_ms;        // 0 when never seen
  uint32_t last_seen_ms;         // 0 when never seen
  uint32_t last_measurement_ms;  // 0 when never measured
  uint32_t awake_window_ms;      // last awake minus first awake, 0 if < 2
};

// One wheel slot. observe() is the only mutation point; status() is pure.
// now_ms is injected by the caller: no wall clock lives in core.
class SensorSlot {
 public:
  // Default slot: index 0xFF, empty counters; exists so bounded arrays
  // of slots can be members and be re-assigned wholesale (registry rows
  // are re-created by assignment, never left half-initialised).
  SensorSlot() : slot_(0xFF), config_{}, counters_{}, last_{}, last_awake_{},
                 ever_heard_(false) {}
  SensorSlot(uint8_t slot_index, const SlotConfig& config);

  // Fold one decode result into the slot. Sleep frames update heard-ness and
  // counters but never produce a measurement.
  void observe(const Reading& reading);

  struct Status {
    Freshness freshness;
    bool has_measurement;
    uint32_t measurement_age_ms;   // 0 when has_measurement is false
    uint32_t heard_age_ms;          // age of the last frame of any kind
    bool ever_heard;
    Reading last;                   // last retained reading (may be asleep)
    Reading last_measurement;       // last AWAKE reading; valid iff
                                    // has_measurement (frozen T1 addition,
                                    // TPMS-003: a sleep frame after a
                                    // measurement must not erase the values)
  };

  Status status(uint32_t now_ms) const;
  const ActivityCounters& activity() const;
  uint8_t slot_index() const;

 private:
  uint8_t slot_;
  SlotConfig config_;
  ActivityCounters counters_{};
  Reading last_{};
  Reading last_awake_{};  // last measurement (Outcome::ok) frame
  bool ever_heard_;
};

}  // namespace tpms
