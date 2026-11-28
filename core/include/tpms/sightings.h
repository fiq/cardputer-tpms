// TPMS bounded replayable sightings log — frozen contract (TPMS-004).
//
// Two tiers, adapted from the MicroPython sibling (app/sightings.py):
//   1. Device summaries (always kept, one bounded row per identity):
//      first/last seen, frame count, best/worst/last RSSI, awake flag,
//      min/max battery, pinned flag, stored-event count.
//   2. Event rings per device: raw advertisement bytes plus time, RSSI,
//      awake flag, decoded values and provenance, so a session can be
//      replayed offline. Only VALUABLE events are stored: a raw-byte
//      change, an awake change, a value change, an RSSI move of at
//      least kSightingsRssiDelta dB, or a kSightingsHeartbeatMs
//      heartbeat; identical repeats bump the count only. The first
//      event is never dropped; when over cap the oldest INTERIOR event
//      is dropped.
//
// Bounds: kSightingsMaxDevices devices, kSightingsNormalEvents /
// kSightingsPinnedEvents per ring. Assigned (pinned) devices keep the
// larger ring and are NEVER evicted; when full, the least-recently-seen
// UNPINNED device is evicted (ties: the earliest-registered one).
//
// Flash persistence is churn-safe: the payload carries pinned device
// events (most recent kSightingsPersistEvents each) plus ALL device
// summaries — never unpinned raw event bytes — and is under 6 KiB.
// Snapshot cadence (interval + dirty gating) is the caller's policy;
// the core just encodes/decodes. Times are rebased on reload so the
// newest seen becomes zero (session-relative ages, wrap-safe).
//
// The log is best-effort by contract: the scan path never depends on
// it (the firmware wraps feed() and ignores failures).
//
// Pure C++17, no heap, no Arduino/NVS dependency.
#pragma once

#include <cstddef>
#include <cstdint>

#include "tpms/protocol.h"
#include "tpms/registry.h"

namespace tpms {

constexpr uint8_t kSightingsMaxDevices = 40;
constexpr uint8_t kSightingsNormalEvents = 6;
constexpr uint8_t kSightingsPinnedEvents = 64;
constexpr uint8_t kSightingsPersistEvents = 24;  // per pinned device, most recent (bounds the flash payload under 6 KiB)
constexpr int16_t kSightingsRssiDelta = 8;       // dB
constexpr uint32_t kSightingsHeartbeatMs = 30000;

constexpr uint8_t kSightingsRecordVersion = 1;
// Worst case: 40 summaries (32 B each) + 4 pinned devices x 32 events
// x 45 B + header + CRC — bounded well under 6 KiB in practice.
constexpr size_t kSightingsRecordMaxBytes = 8192;

struct SightingEvent {
  uint32_t t_ms;
  int16_t rssi_dbm;
  bool awake;
  Source source;
  bool has_battery_mv;
  bool has_pressure;      // pressure_bar
  bool has_temperature;   // temperature_c
  uint16_t battery_mv;
  float pressure_bar;
  float temperature_c;
  uint8_t raw_len;
  uint8_t raw[kMaxFrameLen];
};

struct DeviceSummary {
  SensorIdentity identity{};
  bool occupied = false;
  bool pinned = false;
  uint32_t first_ms = 0;
  uint32_t last_ms = 0;
  uint32_t count = 0;        // every observed frame, stored or not
  int16_t best_rssi = 0;     // 0 = unknown
  int16_t worst_rssi = 0;    // 0 = unknown
  int16_t last_rssi = 0;
  uint16_t min_battery_mv = 0;  // 0 = unknown
  uint16_t max_battery_mv = 0;
  bool awake = false;
  uint8_t event_count = 0;   // events currently retained
};

class Sightings {
 public:
  // Fold one observation. Never throws, never fails the caller: when a
  // new device does not fit, the least-recently-seen unpinned device is
  // evicted; when none can be, the observation updates nothing.
  void observe(const SensorIdentity& identity, const Reading& reading,
               uint32_t now_ms);

  // Pin/unpin identities (assigned wheels). Pinned devices keep the
  // larger ring and are never evicted.
  void set_pinned(const SensorIdentity* identities, uint8_t count);

  const DeviceSummary* summary(uint8_t slot) const;  // nullptr when unoccupied
  const SightingEvent* event(uint8_t slot, uint8_t event_index) const;
  uint8_t device_count() const;

  // Device slot order = registration order; the caller lists slots and
  // can sort by recency for presentation.
  uint8_t device_slot(uint8_t ordinal) const;  // kNoRegistryIndex when past end

  // Mark dirty / query dirtiness (caller's snapshot cadence uses this).
  void clear_dirty();
  bool dirty() const;

  // Rebase after a device-clock restart: shift every stored time so the
  // newest last-seen becomes zero (wrap-safe; session-relative ages).
  void rebase();

  // Flash/replay payload (versioned, CRC'd, bounded). encode returns 0
  // on overflow; decode returns false on any corruption (defaults).
  size_t persist_encode(uint8_t* out, size_t cap) const;
  bool persist_decode(const uint8_t* data, size_t len);

  size_t persist_size_bound() const;  // worst-case encoded size

 private:
  struct Device {
    DeviceSummary summary;
    SightingEvent events[kSightingsPinnedEvents];
    uint32_t registration = 0;  // registration order for deterministic ties
  };

  uint8_t cap_for(const Device& device) const;
  void record_event(Device& device, const Reading& reading, uint32_t now_ms);
  bool is_valuable(const Device& device, const Reading& reading,
                   uint32_t now_ms) const;
  uint8_t find(const SensorIdentity& identity) const;
  bool make_room(uint32_t now_ms);

  Device devices_[kSightingsMaxDevices];
  uint8_t device_count_ = 0;
  uint32_t registrations_ = 0;
  bool dirty_ = false;
};

}  // namespace tpms
