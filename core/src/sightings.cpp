// TPMS bounded replayable sightings log — implementation of sightings.h.
#include "tpms/sightings.h"

#include <cstring>

#include "tpms/assignment_store.h"  // shared CRC32

namespace tpms {
namespace {

const uint8_t kMagic[4] = {'T', 'P', 'S', 'G'};
constexpr size_t kPersistHeader = 6;   // magic(4) + version(1) + device_count(1)
constexpr size_t kPersistCrc = 4;
// Summary: type(1)+addr(6)+flags(2: pinned,awake)+first(4)+last(4)+count(4)
//          +best(2)+worst(2)+last(2)+min(2)+max(2)+events(1) = 31
constexpr size_t kPersistSummary = 32;
// Event: t(4)+rssi(2)+flags(1)+src(1)+mv(2)+psi(2)+c(1)+rawlen(1)+raw(<=31)
constexpr size_t kPersistEventFixed = 14;  // t(4)+rssi(2)+flags(1)+src(1)+mv(2)+psi(2)+c(1)+rawlen(1)
constexpr size_t kPersistEventMax = kPersistEventFixed + kMaxFrameLen;

uint8_t persist_flags(const SightingEvent& event) {
  return static_cast<uint8_t>((event.awake ? 0x01 : 0) |
                              (event.has_battery_mv ? 0x02 : 0) |
                              (event.has_pressure ? 0x04 : 0) |
                              (event.has_temperature ? 0x08 : 0));
}

}  // namespace

uint8_t Sightings::cap_for(const Device& device) const {
  return device.summary.pinned ? kSightingsPinnedEvents : kSightingsNormalEvents;
}

uint8_t Sightings::find(const SensorIdentity& identity) const {
  for (uint8_t i = 0; i < device_count_; ++i) {
    if (devices_[i].summary.occupied &&
        identity_equal(devices_[i].summary.identity, identity)) {
      return i;
    }
  }
  return kNoRegistryIndex;
}

bool Sightings::make_room(uint32_t now_ms) {
  (void)now_ms;
  // Least-recently-seen UNPINNED device; ties evict the earliest
  // registered (scan order + strict < keeps the first).
  uint8_t victim = kNoRegistryIndex;
  uint32_t victim_last = 0;
  for (uint8_t i = 0; i < device_count_; ++i) {
    if (devices_[i].summary.pinned) {
      continue;
    }
    if (victim == kNoRegistryIndex || devices_[i].summary.last_ms < victim_last) {
      victim = i;
      victim_last = devices_[i].summary.last_ms;
    }
  }
  if (victim == kNoRegistryIndex) {
    return false;  // full and fully pinned
  }
  // Compact: shift the tail left (registration order preserved for the
  // remaining devices; the array is small and this is rare).
  for (uint8_t i = victim; i + 1 < device_count_; ++i) {
    devices_[i] = devices_[i + 1];
  }
  devices_[device_count_ - 1] = Device{};
  --device_count_;
  return true;
}

bool Sightings::is_valuable(const Device& device, const Reading& reading,
                            uint32_t now_ms) const {
  if (device.summary.event_count == 0) {
    return true;
  }
  const SightingEvent& last = device.events[device.summary.event_count - 1];
  if (last.raw_len != reading.frame.length ||
      std::memcmp(last.raw, reading.frame.bytes, reading.frame.length) != 0) {
    return true;
  }
  if (last.awake != reading.awake) {
    return true;
  }
  const bool has_mv = reading.has_battery;
  const bool has_psi = reading.has_pressure;
  const bool has_c = reading.has_temperature;
  if (has_mv != last.has_battery_mv || has_psi != last.has_pressure ||
      has_c != last.has_temperature) {
    return true;
  }
  if (has_mv && last.has_battery_mv &&
      reading.raw_battery_mv != last.battery_mv) {
    return true;
  }
  if (has_psi && last.has_pressure &&
      reading.pressure_bar != last.pressure_bar) {
    return true;
  }
  if (has_c && last.has_temperature &&
      reading.temperature_c != last.temperature_c) {
    return true;
  }
  if (last.rssi_dbm != 0 && reading.frame.rssi_dbm != 0) {
    const int16_t delta = static_cast<int16_t>(reading.frame.rssi_dbm - last.rssi_dbm);
    const int16_t magnitude = delta < 0 ? static_cast<int16_t>(-delta) : delta;
    if (magnitude >= kSightingsRssiDelta) {
      return true;
    }
  }
  return static_cast<int32_t>(now_ms - last.t_ms) >=
         static_cast<int32_t>(kSightingsHeartbeatMs);
}

void Sightings::record_event(Device& device, const Reading& reading,
                             uint32_t now_ms) {
  if (!is_valuable(device, reading, now_ms)) {
    return;
  }
  if (device.summary.event_count >= cap_for(device)) {
    // Keep the FIRST event; drop the oldest interior one.
    for (uint8_t i = 1; i + 1 < device.summary.event_count; ++i) {
      device.events[i] = device.events[i + 1];
    }
    --device.summary.event_count;
  }
  SightingEvent& event = device.events[device.summary.event_count++];
  event = SightingEvent{};
  event.t_ms = now_ms;
  event.rssi_dbm = reading.frame.rssi_dbm;
  event.awake = reading.awake;
  event.source = reading.frame.source;  // actual provenance (adv/replay/diag)
  event.has_battery_mv = reading.has_battery;
  event.has_pressure = reading.has_pressure;
  event.has_temperature = reading.has_temperature;
  event.battery_mv = reading.has_battery ? reading.raw_battery_mv : 0;
  event.pressure_bar = reading.has_pressure ? reading.pressure_bar : 0.0F;
  event.temperature_c = reading.has_temperature ? reading.temperature_c : 0.0F;
  event.raw_len = reading.frame.length <= kMaxFrameLen ? reading.frame.length
                                                       : kMaxFrameLen;
  std::memcpy(event.raw, reading.frame.bytes, event.raw_len);
  dirty_ = true;
}

void Sightings::observe(const SensorIdentity& identity, const Reading& reading,
                        uint32_t now_ms) {
  uint8_t idx = find(identity);
  if (idx == kNoRegistryIndex) {
    if (device_count_ >= kSightingsMaxDevices && !make_room(now_ms)) {
      return;  // full and fully pinned: skip, never fail the caller
    }
    if (device_count_ < kSightingsMaxDevices) {
      idx = device_count_++;
      devices_[idx] = Device{};
      devices_[idx].summary.occupied = true;
      devices_[idx].summary.identity = identity;
      devices_[idx].summary.first_ms = now_ms;
      devices_[idx].registration = registrations_++;
      dirty_ = true;
    } else {
      return;
    }
  }
  Device& device = devices_[idx];
  DeviceSummary& s = device.summary;
  s.last_ms = now_ms;
  ++s.count;
  s.awake = reading.awake;
  if (reading.frame.rssi_dbm != 0) {
    s.last_rssi = reading.frame.rssi_dbm;
    if (s.best_rssi == 0 || reading.frame.rssi_dbm > s.best_rssi) {
      s.best_rssi = reading.frame.rssi_dbm;
    }
    if (s.worst_rssi == 0 || reading.frame.rssi_dbm < s.worst_rssi) {
      s.worst_rssi = reading.frame.rssi_dbm;
    }
  }
  if (reading.has_battery) {
    if (s.min_battery_mv == 0 || reading.raw_battery_mv < s.min_battery_mv) {
      s.min_battery_mv = reading.raw_battery_mv;
    }
    if (reading.raw_battery_mv > s.max_battery_mv) {
      s.max_battery_mv = reading.raw_battery_mv;
    }
  }
  record_event(device, reading, now_ms);
  dirty_ = true;  // summaries changed (count/last), not just events
}

void Sightings::set_pinned(const SensorIdentity* identities, uint8_t count) {
  for (uint8_t i = 0; i < device_count_; ++i) {
    devices_[i].summary.pinned = false;
    // Trim an over-cap ring left by unpinning (RAM bound, not persist).
    while (devices_[i].summary.event_count > cap_for(devices_[i])) {
      for (uint8_t e = 1; e + 1 < devices_[i].summary.event_count; ++e) {
        devices_[i].events[e] = devices_[i].events[e + 1];
      }
      --devices_[i].summary.event_count;
    }
  }
  for (uint8_t i = 0; identities != nullptr && i < count; ++i) {
    const uint8_t idx = find(identities[i]);
    if (idx != kNoRegistryIndex) {
      devices_[idx].summary.pinned = true;
      dirty_ = true;
    }
  }
}

const DeviceSummary* Sightings::summary(uint8_t slot) const {
  return slot < device_count_ && devices_[slot].summary.occupied
             ? &devices_[slot].summary
             : nullptr;
}

const SightingEvent* Sightings::event(uint8_t slot, uint8_t event_index) const {
  if (slot >= device_count_ || event_index >= devices_[slot].summary.event_count) {
    return nullptr;
  }
  return &devices_[slot].events[event_index];
}

uint8_t Sightings::device_count() const { return device_count_; }

uint8_t Sightings::device_slot(uint8_t ordinal) const {
  return ordinal < device_count_ ? ordinal : kNoRegistryIndex;
}

void Sightings::clear_dirty() { dirty_ = false; }

bool Sightings::dirty() const { return dirty_; }

void Sightings::rebase() {
  uint32_t newest = 0;
  for (uint8_t i = 0; i < device_count_; ++i) {
    if (devices_[i].summary.last_ms > newest) {
      newest = devices_[i].summary.last_ms;
    }
  }
  if (newest == 0) {
    return;
  }
  for (uint8_t i = 0; i < device_count_; ++i) {
    Device& device = devices_[i];
    // u32 two's complement keeps ordering/spacing: an older time lands
    // "before zero", and ages computed with a signed 32-bit diff stay
    // correct and wrap-safe (never a ~49-day age).
    device.summary.first_ms -= newest;
    device.summary.last_ms -= newest;
    for (uint8_t e = 0; e < device.summary.event_count; ++e) {
      device.events[e].t_ms -= newest;
    }
  }
}

size_t Sightings::persist_size_bound() const {
  size_t total = kPersistHeader + kPersistCrc;
  uint8_t pinned_left = kWheelCount;
  for (uint8_t i = 0; i < device_count_; ++i) {
    total += kPersistSummary;
    if (devices_[i].summary.pinned && pinned_left > 0) {
      --pinned_left;
      uint8_t events = devices_[i].summary.event_count;
      if (events > kSightingsPersistEvents) {
        events = kSightingsPersistEvents;
      }
      total += static_cast<size_t>(events) * kPersistEventMax;
    }
  }
  return total;
}

size_t Sightings::persist_encode(uint8_t* out, size_t cap) const {
  if (out == nullptr || device_count_ > kSightingsMaxDevices) {
    return 0;
  }
  // Count persisted events first to bound the write; at most
  // kWheelCount devices carry pinned events.
  size_t total = kPersistHeader;
  uint8_t pinned_budget = kWheelCount;
  for (uint8_t i = 0; i < device_count_; ++i) {
    total += kPersistSummary;
    if (devices_[i].summary.pinned && pinned_budget > 0) {
      --pinned_budget;
      uint8_t events = devices_[i].summary.event_count;
      if (events > kSightingsPersistEvents) {
        events = kSightingsPersistEvents;
      }
      total += static_cast<size_t>(events) * kPersistEventMax;
    }
  }
  total += kPersistCrc;
  if (total > cap) {
    return 0;
  }

  size_t pos = 0;
  std::memcpy(out + pos, kMagic, 4);
  pos += 4;
  out[pos++] = kSightingsRecordVersion;
  out[pos++] = device_count_;
  uint8_t pinned_left = kWheelCount;
  for (uint8_t i = 0; i < device_count_; ++i) {
    const DeviceSummary& s = devices_[i].summary;
    out[pos++] = s.identity.type;
    std::memcpy(out + pos, s.identity.addr, 6);
    pos += 6;
    out[pos++] = s.pinned ? 1 : 0;
    out[pos++] = s.awake ? 1 : 0;
    auto put32 = [&](uint32_t v) {
      out[pos++] = static_cast<uint8_t>(v & 0xFF);
      out[pos++] = static_cast<uint8_t>((v >> 8) & 0xFF);
      out[pos++] = static_cast<uint8_t>((v >> 16) & 0xFF);
      out[pos++] = static_cast<uint8_t>((v >> 24) & 0xFF);
    };
    auto put16 = [&](uint32_t v) {
      out[pos++] = static_cast<uint8_t>(v & 0xFF);
      out[pos++] = static_cast<uint8_t>((v >> 8) & 0xFF);
    };
    put32(s.first_ms);
    put32(s.last_ms);
    put32(s.count);
    put16(static_cast<uint16_t>(static_cast<uint16_t>(s.best_rssi) & 0xFFFF));
    put16(static_cast<uint16_t>(static_cast<uint16_t>(s.worst_rssi) & 0xFFFF));
    put16(static_cast<uint16_t>(static_cast<uint16_t>(s.last_rssi) & 0xFFFF));
    put16(s.min_battery_mv);
    put16(s.max_battery_mv);
    uint8_t events = s.event_count;
    if (events > kSightingsPersistEvents) {
      events = kSightingsPersistEvents;  // most recent window only
    }
    out[pos++] = events;
    // Persist pinned device events (most recent `events` of the ring),
    // at most kWheelCount pinned devices per payload.
    if (s.pinned && pinned_left > 0) {
      --pinned_left;
      const uint8_t skip = static_cast<uint8_t>(s.event_count - events);
      for (uint8_t e = skip; e < s.event_count; ++e) {
        const SightingEvent& ev = devices_[i].events[e];
        put32(ev.t_ms);
        put16(static_cast<uint16_t>(static_cast<uint16_t>(ev.rssi_dbm) & 0xFFFF));
        out[pos++] = persist_flags(ev);
        out[pos++] = static_cast<uint8_t>(ev.source);
        put16(ev.has_battery_mv ? ev.battery_mv : 0);
        put16(static_cast<uint16_t>(ev.has_pressure
                                        ? static_cast<int16_t>(ev.pressure_bar * 100.0F) & 0xFFFF
                                        : 0));
        out[pos++] = static_cast<uint8_t>(
            static_cast<int8_t>(ev.has_temperature ? ev.temperature_c : 0));
        out[pos++] = ev.raw_len;
        std::memcpy(out + pos, ev.raw, ev.raw_len);
        pos += ev.raw_len;
      }
    }
  }
  const uint32_t crc = assignment_crc32(out + 4, pos - 4);
  out[pos++] = static_cast<uint8_t>(crc & 0xFF);
  out[pos++] = static_cast<uint8_t>((crc >> 8) & 0xFF);
  out[pos++] = static_cast<uint8_t>((crc >> 16) & 0xFF);
  out[pos++] = static_cast<uint8_t>((crc >> 24) & 0xFF);
  return pos;
}

bool Sightings::persist_decode(const uint8_t* data, size_t len) {
  if (data == nullptr || len < kPersistHeader + kPersistCrc ||
      std::memcmp(data, kMagic, 4) != 0 || data[4] != kSightingsRecordVersion) {
    return false;
  }
  const size_t count = data[5];
  if (count > kSightingsMaxDevices) {
    return false;
  }
  // Validate the CRC over the payload before trusting anything.
  // Walk the structure once to find the trailer offset.
  size_t pos = kPersistHeader;
  for (size_t i = 0; i < count; ++i) {
    if (pos + kPersistSummary > len) {
      return false;
    }
    const uint8_t events = data[pos + kPersistSummary - 1];
    const uint8_t pinned = data[pos + 7];  // type(1)+addr(6) then pinned
    pos += kPersistSummary;
    if (pinned) {
      for (size_t e = 0; e < events && e < kSightingsPersistEvents; ++e) {
        if (pos + 16 > len) {
          return false;
        }
        const uint8_t raw_len = data[pos + kPersistEventFixed - 1];
        if (raw_len > kMaxFrameLen || pos + kPersistEventFixed + raw_len > len) {
          return false;
        }
        pos += kPersistEventFixed + raw_len;
      }
    }
  }
  if (pos + kPersistCrc != len) {
    return false;
  }
  uint32_t stored = 0;
  stored |= static_cast<uint32_t>(data[pos]);
  stored |= static_cast<uint32_t>(data[pos + 1]) << 8;
  stored |= static_cast<uint32_t>(data[pos + 2]) << 16;
  stored |= static_cast<uint32_t>(data[pos + 3]) << 24;
  if (assignment_crc32(data + 4, pos - 4) != stored) {
    return false;
  }

  // Validation + CRC above proved the structure, so decode device by
  // device DIRECTLY into the member array: no large stack frame (the old
  // Device[40] local was ~145 KB and overflowed the 8 KB loop stack).
  for (uint8_t i = 0; i < kSightingsMaxDevices; ++i) {
    devices_[i] = Device{};
  }
  device_count_ = 0;
  pos = kPersistHeader;
  for (size_t i = 0; i < count; ++i) {
    Device& device = devices_[device_count_];
    DeviceSummary& s = device.summary;
    s = DeviceSummary{};
    s.occupied = true;
    s.identity.type = data[pos++];
    std::memcpy(s.identity.addr, data + pos, 6);
    pos += 6;
    s.pinned = data[pos++] != 0;
    s.awake = data[pos++] != 0;
    auto get32 = [&]() {
      uint32_t v = static_cast<uint32_t>(data[pos]) |
                   (static_cast<uint32_t>(data[pos + 1]) << 8) |
                   (static_cast<uint32_t>(data[pos + 2]) << 16) |
                   (static_cast<uint32_t>(data[pos + 3]) << 24);
      pos += 4;
      return v;
    };
    auto get16 = [&]() {
      uint32_t v = static_cast<uint32_t>(data[pos]) |
                   (static_cast<uint32_t>(data[pos + 1]) << 8);
      pos += 2;
      return v;
    };
    s.first_ms = get32();
    s.last_ms = get32();
    s.count = get32();
    s.best_rssi = static_cast<int16_t>(get16());
    s.worst_rssi = static_cast<int16_t>(get16());
    s.last_rssi = static_cast<int16_t>(get16());
    s.min_battery_mv = static_cast<uint16_t>(get16());
    s.max_battery_mv = static_cast<uint16_t>(get16());
    const uint8_t events = data[pos++];
    for (size_t e = 0; s.pinned && e < events && e < kSightingsPersistEvents; ++e) {
      SightingEvent& ev = device.events[s.event_count++];
      ev.t_ms = get32();
      ev.rssi_dbm = static_cast<int16_t>(get16());
      const uint8_t flags = data[pos++];
      ev.awake = (flags & 0x01) != 0;
      ev.has_battery_mv = (flags & 0x02) != 0;
      ev.has_pressure = (flags & 0x04) != 0;
      ev.has_temperature = (flags & 0x08) != 0;
      ev.source = static_cast<Source>(data[pos++] & 0x03);  // preserved
      ev.battery_mv = static_cast<uint16_t>(get16());
      const uint16_t psi_raw = static_cast<uint16_t>(get16());
      ev.pressure_bar = ev.has_pressure ? static_cast<float>(static_cast<int16_t>(psi_raw)) / 100.0F : 0.0F;
      // The byte is ALWAYS consumed (encode always writes it); only the
      // value is conditional. Conditional consumption misaligned records.
      const int8_t temperature = static_cast<int8_t>(data[pos++]);
      ev.temperature_c = ev.has_temperature ? static_cast<float>(temperature) : 0.0F;
      ev.raw_len = data[pos++];
      if (ev.raw_len > kMaxFrameLen) {
        // Defensive: validation already proved the structure, but never
        // leave a partially-mutated log if it somehow diverges.
        for (uint8_t r = 0; r < kSightingsMaxDevices; ++r) {
          devices_[r] = Device{};
        }
        device_count_ = 0;
        return false;
      }
      std::memcpy(ev.raw, data + pos, ev.raw_len);
      pos += ev.raw_len;
    }
    ++device_count_;
  }
  dirty_ = false;
  return true;
}

}  // namespace tpms
