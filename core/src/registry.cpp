// TPMS bounded sensor registry — implementation of registry.h.
#include "tpms/registry.h"

#include <cstdio>
#include <cstring>

namespace tpms {

bool identity_equal(const SensorIdentity& a, const SensorIdentity& b) {
  return a.type == b.type && std::memcmp(a.addr, b.addr, 6) == 0;
}

bool identity_is_set(const SensorIdentity& id) {
  static const SensorIdentity kZero = {{0, 0, 0, 0, 0, 0}, 0};
  return !identity_equal(id, kZero);
}

void identity_to_hex(const SensorIdentity& id, char* out, size_t cap) {
  // Display convention only: big-endian hex of the on-air bytes.
  std::snprintf(out, cap, "%02X:%02X:%02X:%02X:%02X:%02X", id.addr[0],
                id.addr[1], id.addr[2], id.addr[3], id.addr[4], id.addr[5]);
}

SensorRegistry::SensorRegistry(const SlotConfig& config) : config_(config) {
  for (uint8_t i = 0; i < kRegistryMax; ++i) {
    rows_[i].slot = SensorSlot(i, config_);
  }
}

bool SensorRegistry::is_protected(uint8_t index) const {
  // FAIL CLOSED: while no binding probe is installed, every row is
  // treated as protected so a missing wiring can never evict a
  // wheel-bound sensor. The firmware always installs the probe.
  if (bind_fn_ == nullptr) {
    return true;
  }
  return bind_fn_(bind_ctx_, index);
}

uint8_t SensorRegistry::observe(const SensorIdentity& identity,
                                const Reading& reading, uint32_t now_ms) {
  (void)now_ms;  // timestamps live inside the Reading (frame.received_ms)
  if (!identity_is_set(identity)) {
    return kNoRegistryIndex;  // the all-zero identity is the unset sentinel
  }
  const uint8_t existing = find(identity);
  if (existing != kNoRegistryIndex) {
    rows_[existing].slot.observe(reading);
    // Display-only smoothing (EMA 1/3 new + 2/3 old); never identity.
    if (reading.frame.rssi_dbm != 0) {
      int32_t avg = rows_[existing].rssi_avg;
      if (avg == 0) {
        avg = reading.frame.rssi_dbm;
      } else {
        avg = (avg * 2 + reading.frame.rssi_dbm) / 3;
      }
      rows_[existing].rssi_avg = static_cast<int16_t>(avg);
    }
    return existing;
  }

  // Lowest free index first (stable pseudonyms; index reuse only after
  // an eviction or release).
  uint8_t free_row = kNoRegistryIndex;
  for (uint8_t i = 0; i < kRegistryMax; ++i) {
    if (!rows_[i].occupied) {
      free_row = i;
      break;
    }
  }

  if (free_row == kNoRegistryIndex) {
    // Full: evict the longest-unheard UNBOUND row; ties evict the
    // HIGHEST index (keeps lower pseudonyms stable). Bound rows and
    // still-live neighbours are never displaced here; the caller
    // counts refused frames honestly.
    uint8_t victim = kNoRegistryIndex;
    uint32_t victim_last = 0;
    for (uint8_t i = 0; i < kRegistryMax; ++i) {
      if (is_protected(i)) {
        continue;
      }
      const uint32_t last = rows_[i].slot.activity().last_seen_ms;
      // Signed diff keeps ordering sane across the u32 millis rollover.
      if (victim == kNoRegistryIndex ||
          static_cast<int32_t>(last - victim_last) <= 0) {
        victim = i;
        victim_last = last;
      }
    }
    if (victim == kNoRegistryIndex) {
      return kNoRegistryIndex;  // full and fully bound
    }
    free_row = victim;
  }

  Row& row = rows_[free_row];
  row.occupied = true;
  row.identity = identity;
  row.rssi_avg = reading.frame.rssi_dbm;
  row.slot = SensorSlot(free_row, config_);
  row.slot.observe(reading);
  return free_row;
}

uint8_t SensorRegistry::find(const SensorIdentity& identity) const {
  for (uint8_t i = 0; i < kRegistryMax; ++i) {
    if (rows_[i].occupied && identity_equal(rows_[i].identity, identity)) {
      return i;
    }
  }
  return kNoRegistryIndex;
}

bool SensorRegistry::occupied(uint8_t index) const {
  return index < kRegistryMax && rows_[index].occupied;
}

const SensorSlot* SensorRegistry::slot(uint8_t index) const {
  return occupied(index) ? &rows_[index].slot : nullptr;
}

SensorSlot* SensorRegistry::slot(uint8_t index) {
  return occupied(index) ? &rows_[index].slot : nullptr;
}

const SensorIdentity& SensorRegistry::identity(uint8_t index) const {
  static const SensorIdentity kEmpty{};
  return index < kRegistryMax ? rows_[index].identity : kEmpty;
}

uint8_t SensorRegistry::occupied_indices(uint8_t* out, uint8_t cap) const {
  uint8_t n = 0;
  for (uint8_t i = 0; i < kRegistryMax && n < cap; ++i) {
    if (rows_[i].occupied) {
      out[n++] = i;
    }
  }
  return n;
}

bool SensorRegistry::release(uint8_t index) {
  if (!occupied(index)) {
    return false;
  }
  rows_[index].occupied = false;
  rows_[index].identity = SensorIdentity{};
  rows_[index].rssi_avg = 0;
  rows_[index].slot = SensorSlot(index, config_);
  return true;
}

uint8_t SensorRegistry::occupied_count() const {
  uint8_t n = 0;
  for (uint8_t i = 0; i < kRegistryMax; ++i) {
    if (rows_[i].occupied) {
      ++n;
    }
  }
  return n;
}

uint8_t SensorRegistry::span() const {
  uint8_t highest = 0;
  for (uint8_t i = 0; i < kRegistryMax; ++i) {
    if (rows_[i].occupied) {
      highest = static_cast<uint8_t>(i + 1);
    }
  }
  return highest;
}

int16_t SensorRegistry::smoothed_rssi(uint8_t index) const {
  if (!occupied(index)) {
    return 0;
  }
  return rows_[index].rssi_avg;
}

uint8_t SensorRegistry::strongest_nearby(uint32_t now_ms,
                                         uint32_t window_ms) const {
  uint8_t best = kNoRegistryIndex;
  int16_t best_rssi = -32768;
  for (uint8_t i = 0; i < kRegistryMax; ++i) {
    if (!rows_[i].occupied || rows_[i].rssi_avg == 0) {
      continue;
    }
    const uint32_t last = rows_[i].slot.activity().last_seen_ms;
    const int32_t age = static_cast<int32_t>(now_ms - last);  // wrap-safe
    if (age < 0 || static_cast<uint32_t>(age) > window_ms) {
      continue;
    }
    if (rows_[i].rssi_avg > best_rssi) {
      best = i;
      best_rssi = rows_[i].rssi_avg;
    }
  }
  return best;
}

void SensorRegistry::set_binding_probe(BindFn fn, void* ctx) {
  bind_fn_ = fn;
  bind_ctx_ = ctx;
}

}  // namespace tpms
