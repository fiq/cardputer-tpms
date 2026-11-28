// TPMS bounded sensor registry — frozen contract (TPMS-004).
//
// Up to kRegistryMax sensors tracked under stable identities, SEPARATE
// from the four wheel bindings (wheels.h). A registry row is keyed by
// SensorIdentity: the 6 raw address bytes in on-air order AND the BLE
// address type — the same bytes with a different type are a different
// sensor (sibling ADR-0003 practice). Rows are handed out in
// first-sighting index order; an evicted row frees its index for the
// next newcomer, so "first-sighting order" degrades to index order
// after reuse. A retained sensor keeps its index and counters while it
// exists (stability).
//
// Eviction is deterministic and fair: when full, a newly heard sensor
// evicts the longest-unheard UNBOUND row (ties evict the HIGHEST index,
// a deliberate deviation from the sibling which evicts the lower —
// keeping lower indices stable protects pseudonyms the operator has
// already seen). Wheel-bound rows are NEVER evicted. Signal strength is
// never an eviction input; the smoothed RSSI below is display-only
// (strongest marker + bars), never identity.
//
// Pure C++17, no heap, no Arduino/BLE dependency.
#pragma once

#include <cstdint>

#include "tpms/protocol.h"
#include "tpms/state.h"

namespace tpms {

constexpr uint8_t kRegistryMax = 32;

// Sentinel: no registry row (also "identity unset" in persisted records).
constexpr uint8_t kNoRegistryIndex = 0xFF;

struct SensorIdentity {
  uint8_t addr[6];  // on-air byte order, verbatim from the radio adapter
  uint8_t type;     // opaque BLE address type byte (0 public, 1 random,
                    // other values accepted as-is on load)
};

bool identity_equal(const SensorIdentity& a, const SensorIdentity& b);

// False only for the all-zero identity (persisted "no binding" marker).
bool identity_is_set(const SensorIdentity& id);

// Display-only big-endian hex "01:23:45:67:89:AB" (+ type suffix handled
// by callers). Never used for identity comparison.
void identity_to_hex(const SensorIdentity& id, char* out, size_t cap);

// One bounded registry. now_ms is caller-injected: no wall clock here.
class SensorRegistry {
 public:
  explicit SensorRegistry(const SlotConfig& config);

  // Fold one decoded reading for an identity. Returns the row index the
  // reading landed on, or kNoRegistryIndex when the frame could not be
  // tracked (registry full and every row wheel-bound — caller counts it
  // as untracked, per frame, never as an identity).
  uint8_t observe(const SensorIdentity& identity, const Reading& reading,
                  uint32_t now_ms);

  // Existing row for an identity, or kNoRegistryIndex. Never creates.
  uint8_t find(const SensorIdentity& identity) const;

  bool occupied(uint8_t index) const;
  const SensorSlot* slot(uint8_t index) const;      // nullptr when unoccupied/out of range
  SensorSlot* slot(uint8_t index);                   // mutable fold access (firmware)
  const SensorIdentity& identity(uint8_t index) const;  // valid iff occupied

  // Occupied row indices in index order (holes skipped) into `out`
  // (capacity kRegistryMax); returns the occupied count.
  uint8_t occupied_indices(uint8_t* out, uint8_t cap) const;

  // Free a row (operator release path). Returns false when out of range
  // or already free. The caller's policy decides whether the row is
  // bound; this call itself never checks bindings.
  bool release(uint8_t index);

  uint8_t occupied_count() const;
  // Highest occupied index + 1 (the span a naive listing would walk).
  uint8_t span() const;

  // Display-only smoothed RSSI (EMA: 1/3 new + 2/3 old, sibling
  // rssi_avg); 0 when the row never carried an RSSI.
  int16_t smoothed_rssi(uint8_t index) const;

  // Strongest occupied row by smoothed RSSI among rows heard within
  // window_ms; kNoRegistryIndex when none qualifies. DISPLAY ONLY.
  uint8_t strongest_nearby(uint32_t now_ms, uint32_t window_ms) const;

  // Bindings provider (inverted dependency: the registry never owns the
  // assignment model; eviction protection queries it).
  using BindFn = bool (*)(void* ctx, uint8_t registry_index);
  void set_binding_probe(BindFn fn, void* ctx);

 private:
  bool is_protected(uint8_t index) const;

  SlotConfig config_;
  struct Row {
    bool occupied = false;
    SensorIdentity identity{};
    SensorSlot slot;      // slot_index() == row index
    int16_t rssi_avg = 0; // display-only smoothed RSSI; 0 = unknown
  };
  Row rows_[kRegistryMax];
  BindFn bind_fn_ = nullptr;
  void* bind_ctx_ = nullptr;
};

}  // namespace tpms
