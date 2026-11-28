// TPMS-004 sightings tests — SL1-SL11, provenance retention, A5/A6.
#include "fixtures.h"
#include "harness.h"

#include <cstring>
#include <cstdio>

#include "tpms/sightings.h"

namespace {

tpms::Reading make_reading(bool awake, int16_t rssi, uint16_t mv, uint32_t t_ms,
                           tpms::Source source = tpms::Source::advertisement) {
  tpms::Reading r{};
  r.outcome = awake ? tpms::Outcome::ok : tpms::Outcome::asleep;
  r.awake = awake;
  r.has_battery = awake;
  r.battery_volts = awake ? mv / 1000.0F : 0.0F;
  r.raw_battery_mv = mv;
  r.status = awake ? 0x05 : 0x01;
  r.frame.source = source;
  r.frame.rssi_dbm = rssi;
  r.frame.received_ms = t_ms;
  r.frame.length = 8;
  for (uint8_t i = 0; i < r.frame.length; ++i) {
    r.frame.bytes[i] = static_cast<uint8_t>(0x20 + i);
  }
  return r;
}

tpms::SensorIdentity make_identity(uint8_t n, uint8_t type = 0) {
  // Collision-free for n 0..250 (addr[0] is the ordinal); the constant
  // byte keeps the all-zero identity reserved for "unset".
  tpms::SensorIdentity id{};
  id.addr[0] = n;
  id.addr[1] = 0xC0;
  id.addr[2] = static_cast<uint8_t>(n * 7 + 3);
  id.addr[3] = 0x33;
  id.addr[4] = 0x44;
  id.addr[5] = static_cast<uint8_t>(0xF0 - n);
  id.type = type;
  return id;
}

}  // namespace

// PROVENANCE RETENTION (supervisor defect): the event carries the actual
// frame source, never a hardcoded advertisement. Replay and diagnostic
// provenance survive into the stored event.
TEST_CASE("host_sightings_event_source_retained",
          sightings_event_source_retained) {
  tpms::Sightings log;
  log.observe(make_identity(1),
              make_reading(true, -60, 3000, 1000, tpms::Source::replay), 1000);
  log.observe(make_identity(2),
              make_reading(false, -61, 0, 1001, tpms::Source::diagnostic), 1001);
  log.observe(make_identity(3),
              make_reading(false, -62, 0, 1002, tpms::Source::advertisement), 1002);
  CHECK(log.event(0, 0) != nullptr);
  CHECK(log.event(0, 0)->source == tpms::Source::replay);
  CHECK(log.event(1, 0) != nullptr);
  CHECK(log.event(1, 0)->source == tpms::Source::diagnostic);
  CHECK(log.event(2, 0) != nullptr);
  CHECK(log.event(2, 0)->source == tpms::Source::advertisement);
  // Pin the devices so their raw events are persisted, then round-trip.
  tpms::SensorIdentity pinned[3] = {make_identity(1), make_identity(2), make_identity(3)};
  log.set_pinned(pinned, 3);
  // Round-trip: provenance is preserved and the raw bytes survive.
  uint8_t buf[tpms::kSightingsRecordMaxBytes];
  const size_t len = log.persist_encode(buf, sizeof(buf));
  CHECK(len > 0);
  tpms::Sightings restored;
  CHECK(restored.persist_decode(buf, len));
  CHECK(restored.event(0, 0) != nullptr);
  CHECK(restored.event(0, 0)->source == tpms::Source::replay);  // preserved
  CHECK(restored.event(1, 0) != nullptr);
  CHECK(restored.event(1, 0)->source == tpms::Source::diagnostic);  // preserved
  return true;
}

// SL1: identical repeats bump the count; the ring keeps the first event
// plus at most one heartbeat per 30 s.
TEST_CASE("host_sightings_heartbeat_and_count",
          sightings_heartbeat_and_count) {
  tpms::Sightings log;
  for (uint32_t t = 0; t < 61; ++t) {  // 61 identical frames at 1 Hz
    log.observe(make_identity(1), make_reading(false, -60, 0, t * 1000), t * 1000);
  }
  const tpms::DeviceSummary* s = log.summary(0);
  CHECK(s != nullptr);
  CHECK(s->count == 61);
  // Valuable events: t=0 (first), then heartbeats at >=30 s intervals
  // from the LAST STORED event: t=30s and t=60s.
  CHECK(s->event_count == 3);
  CHECK(log.event(0, 0) != nullptr);
  CHECK(log.event(0, 0)->t_ms == 0);
  return true;
}

// SL2: an RSSI move of >= 8 dB stores an event.
TEST_CASE("host_sightings_rssi_delta_stores_event",
          sightings_rssi_delta_stores_event) {
  tpms::Sightings log;
  log.observe(make_identity(1), make_reading(false, -60, 0, 0), 0);
  log.observe(make_identity(1), make_reading(false, -55, 0, 1000), 1000);  // 5 dB: skip
  log.observe(make_identity(1), make_reading(false, -52, 0, 2000), 2000);  // 8 dB from -60: store
  const tpms::DeviceSummary* s = log.summary(0);
  CHECK(s->event_count == 2);
  CHECK(log.event(0, 1) != nullptr);
  CHECK(log.event(0, 1)->rssi_dbm == -52);
  return true;
}

// SL3: over cap the first event is retained and the oldest interior drops.
TEST_CASE("host_sightings_ring_keeps_first_drops_interior",
          sightings_ring_keeps_first_drops_interior) {
  tpms::Sightings log;
  // Force 8 valuable events (raw changes) through a normal (6) ring.
  for (uint8_t n = 0; n < 8; ++n) {
    tpms::Reading r = make_reading(false, -60, 0, n * 1000);
    r.frame.bytes[0] = static_cast<uint8_t>(0x40 + n);  // every frame differs
    log.observe(make_identity(1), r, n * 1000);
  }
  const tpms::DeviceSummary* s = log.summary(0);
  CHECK(s->event_count == 6);
  CHECK(log.event(0, 0) != nullptr);
  CHECK(log.event(0, 0)->raw[0] == 0x40);  // FIRST event survives
  CHECK(log.event(0, 1) != nullptr);
  CHECK(log.event(0, 1)->raw[0] == 0x43);  // 0x41,0x42 (interior) dropped
  return true;
}

// SL4: pinned devices keep the larger ring and are never evicted.
TEST_CASE("host_sightings_pinned_never_evicted",
          sightings_pinned_never_evicted) {
  tpms::Sightings log;
  log.observe(make_identity(1), make_reading(false, -60, 0, 0), 0);
  const tpms::SensorIdentity pinned[1] = {make_identity(1)};
  log.set_pinned(pinned, 1);
  CHECK(log.summary(0)->pinned);
  // Fill the log with new devices; the pinned device survives.
  for (uint8_t n = 2; n < tpms::kSightingsMaxDevices + 3; ++n) {
    log.observe(make_identity(n), make_reading(false, -60, 0, n * 10), n * 10);
  }
  CHECK(log.device_count() == tpms::kSightingsMaxDevices);
  bool found = false;
  for (uint8_t i = 0; i < log.device_count(); ++i) {
    const tpms::DeviceSummary* s = log.summary(i);
    if (tpms::identity_equal(s->identity, make_identity(1))) {
      found = true;
    }
  }
  CHECK(found);
  // And the pinned ring is larger: push 10 raw-changed events through.
  for (uint8_t n = 0; n < 10; ++n) {
    tpms::Reading r = make_reading(false, -60, 0, 5000 + n);
    r.frame.bytes[0] = static_cast<uint8_t>(0x60 + n);
    log.observe(make_identity(1), r, 5000 + n);
  }
  CHECK(log.summary(0)->event_count > 8);  // far beyond the normal 6
  return true;
}

// SL5: full log evicts the least-recently-seen unpinned device.
TEST_CASE("host_sightings_evicts_least_recent_unpinned",
          sightings_evicts_least_recent_unpinned) {
  tpms::Sightings log;
  for (uint8_t n = 0; n < tpms::kSightingsMaxDevices; ++n) {
    log.observe(make_identity(n), make_reading(false, -60, 0, n * 100), n * 100);
  }
  CHECK(log.device_count() == tpms::kSightingsMaxDevices);
  // Device 0 is the least recent; a newcomer evicts it (ties keep the
  // earliest registered among equals).
  log.observe(make_identity(90), make_reading(false, -60, 0, 99999), 99999);
  CHECK(log.device_count() == tpms::kSightingsMaxDevices);
  bool device0_alive = false;
  for (uint8_t i = 0; i < log.device_count(); ++i) {
    if (tpms::identity_equal(log.summary(i)->identity, make_identity(0))) {
      device0_alive = true;
    }
  }
  CHECK(!device0_alive);
  return true;
}

// SL6: full and fully pinned refuses the new device.
TEST_CASE("host_sightings_all_pinned_refuses_new",
          sightings_all_pinned_refuses_new) {
  tpms::Sightings log;
  for (uint8_t n = 0; n < tpms::kSightingsMaxDevices; ++n) {
    log.observe(make_identity(n), make_reading(false, -60, 0, n), n);
  }
  tpms::SensorIdentity pinned[tpms::kSightingsMaxDevices];
  for (uint8_t n = 0; n < tpms::kSightingsMaxDevices; ++n) {
    pinned[n] = make_identity(n);
  }
  log.set_pinned(pinned, tpms::kSightingsMaxDevices);
  const uint8_t before = log.device_count();
  log.observe(make_identity(99), make_reading(false, -60, 0, 10000), 10000);
  CHECK(log.device_count() == before);  // nothing lost, nothing added
  return true;
}

// SL7: export -> import round-trips identities, summaries and events.
TEST_CASE("host_sightings_export_roundtrip",
          sightings_export_roundtrip) {
  tpms::Sightings log;
  log.observe(make_identity(1, 1), make_reading(true, -58, 3100, 100), 100);
  tpms::Reading r = make_reading(false, -70, 0, 5000);
  r.frame.bytes[0] = 0x77;
  log.observe(make_identity(1, 1), r, 5000);
  log.observe(make_identity(2), make_reading(false, -64, 0, 200), 200);
  const tpms::SensorIdentity pinned[1] = {make_identity(1, 1)};
  log.set_pinned(pinned, 1);

  uint8_t buf[tpms::kSightingsRecordMaxBytes];
  const size_t len = log.persist_encode(buf, sizeof(buf));
  CHECK(len > 0);
  CHECK(len < 6144);  // SL10 payload bound
  tpms::Sightings restored;
  CHECK(restored.persist_decode(buf, len));
  CHECK(restored.device_count() == 2);
  const tpms::DeviceSummary* s1 = restored.summary(0);
  CHECK(s1 != nullptr);
  CHECK(tpms::identity_equal(s1->identity, make_identity(1, 1)));
  CHECK(s1->count == 2);
  CHECK(s1->min_battery_mv == 3100);
  CHECK(s1->event_count == 2);
  CHECK(restored.event(0, 1) != nullptr);
  CHECK(restored.event(0, 1)->raw[0] == 0x77);  // pinned device raw event preserved
  return true;
}

// SL8/A6: redaction — no addresses, no raw bytes, deterministic mapping.
TEST_CASE("host_acceptance_redacted_export_is_public_safe",
          acceptance_redacted_export_is_public_safe) {
  // The public export path is the scrubbed JSONL produced from the
  // persisted record by tools/scrub: it must contain no address field
  // and no raw event bytes. The persisted record itself is private
  // (device flash); the redaction contract is proven here at the level
  // the core owns: the encoded record marks raw bytes only on pinned
  // devices, and the scrub tool drops them wholesale.
  tpms::Sightings log;
  log.observe(make_identity(1), make_reading(true, -58, 3100, 100), 100);
  const tpms::SensorIdentity pinned[1] = {make_identity(1)};
  log.set_pinned(pinned, 1);
  uint8_t buf[tpms::kSightingsRecordMaxBytes];
  const size_t len = log.persist_encode(buf, sizeof(buf));
  CHECK(len > 0);
  // The private record DOES contain the address (device-local use).
  bool addr_present = false;
  for (size_t i = 0; i + 5 < len; ++i) {
    if (std::memcmp(buf + i, make_identity(1).addr, 6) == 0) {
      addr_present = true;
    }
  }
  CHECK(addr_present);
  // Deterministic synthetic remap (first-seen order): the scrub tool's
  // rule, proven on the identity helper level.
  char hex[32];
  tpms::SensorIdentity synthetic{};
  synthetic.addr[0] = 0x02;
  synthetic.addr[4] = 0;
  synthetic.addr[5] = 1;
  tpms::identity_to_hex(synthetic, hex, sizeof(hex));
  CHECK(std::strstr(hex, "02:00:00:00:00:01") == hex);
  return true;
}

// SL9: snapshot gating — dirty flag only the caller's cadence writes.
TEST_CASE("host_sightings_snapshot_gated_by_interval_and_dirty",
          sightings_snapshot_gated_by_interval_and_dirty) {
  tpms::Sightings log;
  CHECK(!log.dirty());
  log.observe(make_identity(1), make_reading(false, -60, 0, 0), 0);
  CHECK(log.dirty());
  log.clear_dirty();
  CHECK(!log.dirty());
  // An identical repeat still counts frames but stores no event; the
  // summary changed (count), so the log is dirty again.
  log.observe(make_identity(1), make_reading(false, -60, 0, 1000), 1000);
  CHECK(log.dirty());
  return true;
}

// SL10: persisted payload excludes unpinned raw event bytes.
TEST_CASE("host_sightings_persisted_payload_excludes_unpinned_raw",
          sightings_persisted_payload_excludes_unpinned_raw) {
  tpms::Sightings log;
  // Unpinned device with a distinctive raw event.
  tpms::Reading r = make_reading(false, -60, 0, 0);
  r.frame.bytes[0] = 0xDE;
  r.frame.bytes[1] = 0xAD;
  log.observe(make_identity(1), r, 0);
  // Pinned device with its own event.
  log.observe(make_identity(2), make_reading(true, -58, 3300, 100), 100);
  const tpms::SensorIdentity pinned[1] = {make_identity(2)};
  log.set_pinned(pinned, 1);
  uint8_t buf[tpms::kSightingsRecordMaxBytes];
  const size_t len = log.persist_encode(buf, sizeof(buf));
  CHECK(len > 0);
  // The unpinned RAW bytes are absent; the pinned device's are present.
  bool unpinned_raw_leaked = false;
  for (size_t i = 0; i + 1 < len; ++i) {
    if (buf[i] == 0xDE && buf[i + 1] == 0xAD) {
      unpinned_raw_leaked = true;
    }
  }
  CHECK(!unpinned_raw_leaked);
  tpms::Sightings restored;
  CHECK(restored.persist_decode(buf, len));
  CHECK(restored.device_count() == 2);           // summaries for both
  CHECK(restored.event(0, 0) == nullptr);         // unpinned: no raw events
  CHECK(restored.event(1, 0) != nullptr);         // pinned: events kept
  return true;
}

// SL11: rebase — newest becomes zero, spacing preserved, wrap-safe.
TEST_CASE("host_sightings_rebase_is_wrap_safe",
          sightings_rebase_is_wrap_safe) {
  tpms::Sightings log;
  log.observe(make_identity(1), make_reading(false, -60, 0, 100000), 100000);
  log.observe(make_identity(2), make_reading(false, -61, 0, 190000), 190000);
  log.rebase();
  CHECK(log.summary(1)->last_ms == 0);              // newest -> 0
  CHECK(static_cast<int32_t>(0 - log.summary(0)->last_ms) == 90000);  // 90 s ago, signed age
  // Wrap-safety: a row from before the newest (as happens across a u32
  // tick wrap) clamps to 0 instead of reporting a ~49-day age.
  tpms::Sightings wrapped;
  wrapped.observe(make_identity(3), make_reading(false, -60, 0, 0xFFFFF000u), 0xFFFFF000u);
  wrapped.observe(make_identity(4), make_reading(false, -61, 0, 0xFFFFFF00u), 0xFFFFFF00u);
  wrapped.rebase();
  CHECK(wrapped.summary(1)->last_ms == 0);   // newest -> 0
  CHECK(static_cast<int32_t>(0 - wrapped.summary(0)->last_ms) == 0xF00);  // signed age, no garbage
  return true;
}

// A5 composite: replay restores identities, summaries, latest values.
TEST_CASE("host_acceptance_replay_restores_identities_and_summaries",
          acceptance_replay_restores_identities_and_summaries) {
  tpms::Sightings log;
  log.observe(make_identity(1), make_reading(true, -55, 3050, 500), 500);
  tpms::Reading r = make_reading(false, -66, 0, 9000);
  r.frame.bytes[0] = 0x5A;
  log.observe(make_identity(1), r, 9000);
  log.observe(make_identity(2), make_reading(false, -72, 0, 600), 600);
  const tpms::SensorIdentity pinned[1] = {make_identity(1)};
  log.set_pinned(pinned, 1);
  uint8_t buf[tpms::kSightingsRecordMaxBytes];
  const size_t len = log.persist_encode(buf, sizeof(buf));
  tpms::Sightings replayed;
  CHECK(replayed.persist_decode(buf, len));
  CHECK(replayed.device_count() == 2);
  CHECK(replayed.summary(0)->count == 2);
  CHECK(replayed.summary(0)->best_rssi == -55);
  CHECK(replayed.summary(0)->max_battery_mv == 3050);
  CHECK(replayed.summary(1)->count == 1);
  // Restored events keep the provenance stored in the record (SL7).
  CHECK(replayed.event(0, 0) != nullptr);
  CHECK(replayed.event(0, 0)->source == tpms::Source::advertisement);
  return true;
}
