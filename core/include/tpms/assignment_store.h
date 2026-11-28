// TPMS wheel-assignment persistence — frozen contract (TPMS-004).
//
// Wheel bindings persist ACROSS REBOOTS keyed by sensor identity
// (address AND address type — never the sighting order or RSSI). The
// record is versioned and CRC-protected; ANY corruption (bad magic,
// unknown version, bad CRC, malformed MAC, duplicate entries, count
// beyond capacity) yields DEFAULTS on load, never a crash and never
// partial trust. Storage goes through an injectable adapter so host
// tests prove the semantics and the firmware supplies the real one.
//
// Churn safety: a save is REQUESTED only when the committed assignment
// set changes (confirm, undo, reset-to-defaults path); observing
// sensors never writes.
//
// Record layout (little-endian byte order, v1):
//   offset 0  magic "TPAS" (4 bytes)
//   offset 4  version (u8, = 1)
//   offset 5  count (u8, number of entries that follow)
//   offset 6  entries: count x { wheel u8 (1..4), addr_type u8 (opaque),
//             addr[6] on-air byte order } = 8 bytes each
//   last 4    CRC32 (IEEE) over bytes [4, len-4) (version..entries)
//
// Pure C++17, no heap, no Arduino/NVS dependency.
#pragma once

#include <cstddef>
#include <cstdint>

#include "tpms/registry.h"
#include "tpms/wheels.h"

namespace tpms {

constexpr uint8_t kAssignmentRecordVersion = 1;
// v1 record: 6 header/magic bytes + 4*8 entries + 4 CRC.
constexpr size_t kAssignmentRecordMaxBytes = 42;

// Injectable storage. Both calls are all-or-nothing; read returns false
// when nothing is stored yet (first boot). The adapter owns any
// platform locking; core calls it only from the loop task.
class StorageAdapter {
 public:
  virtual ~StorageAdapter() = default;
  virtual bool read(uint8_t* buf, size_t cap, size_t* len_out) = 0;
  virtual bool write(const uint8_t* buf, size_t len) = 0;
};

struct WheelBinding {
  Wheel wheel;
  SensorIdentity identity;
};

// Maximum persisted bindings: every wheel.
constexpr uint8_t kMaxBindings = kWheelCount;

struct LoadResult {
  bool ok;                        // a well-formed record was present
  uint8_t binding_count;          // valid when ok
  WheelBinding bindings[kMaxBindings];
};

// CRC32 (IEEE 802.3, poly 0xEDB88320), no table, for the record trailer.
uint32_t assignment_crc32(const uint8_t* data, size_t len);

// Encode the current bindings. Returns 0 when out is too small or any
// binding is invalid (unset identity, unassigned wheel). wheel values
// are stored as wheel_index()+1; a later duplicate wheel or identity
// never occurs from the model (one wheel per slot) but encode() keeps
// the FIRST occurrence defensively.
size_t encode_assignments(const WheelBinding* bindings, uint8_t count,
                          uint8_t* out, size_t cap);

// Decode and validate. Any problem returns {ok=false} — the caller then
// boots with defaults. Deterministic rules: first occurrence wins for
// duplicate wheels and duplicate identities; address type is opaque;
// only the MAC (non-zero, exactly 6 bytes) is validated.
LoadResult decode_assignments(const uint8_t* data, size_t len);

// Convenience: load through an adapter (read=false -> defaults).
LoadResult load_assignments(StorageAdapter& storage);

// Encode current bindings and write through the adapter. Returns false
// when encoding fails or the adapter write fails.
bool save_assignments(StorageAdapter& storage, const WheelBinding* bindings,
                      uint8_t count);

}  // namespace tpms
