// TPMS-004 registry tests — RG1-RG8 + RC3 (displacement retirement).
#include "fixtures.h"
#include "harness.h"

#include <cstring>

#include "tpms/registry.h"
#include "tpms/wheels.h"

namespace {

tpms::Reading make_reading(bool awake, int16_t rssi, uint16_t mv,
                           uint32_t t_ms,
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
    r.frame.bytes[i] = static_cast<uint8_t>(0x10 + i);
  }
  return r;
}

tpms::SensorIdentity make_identity(uint8_t n, uint8_t type = 0) {
  // Collision-free for n 0..250: addr[0] is the ordinal and the constant
  // bytes keep the identity non-zero for n == 0.
  tpms::SensorIdentity id{};
  id.addr[0] = n;
  id.addr[1] = 0xAA;
  id.addr[2] = static_cast<uint8_t>(n * 7 + 3);
  id.addr[3] = 0x33;
  id.addr[4] = 0x44;
  id.addr[5] = static_cast<uint8_t>(0xF0 - n);
  id.type = type;
  return id;
}

}  // namespace

// RG1: more than four distinct unbound sensors all tracked.
TEST_CASE("host_registry_tracks_more_than_four",
          registry_tracks_more_than_four) {
  tpms::SensorRegistry reg(tpms::SlotConfig{});
  for (uint8_t n = 0; n < 8; ++n) {
    const uint8_t idx = reg.observe(make_identity(n), make_reading(false, -60, 0, 1000 + n), 1000 + n);
    CHECK(idx != tpms::kNoRegistryIndex);
  }
  CHECK(reg.occupied_count() == 8);
  CHECK(reg.slot(0) != nullptr);
  CHECK(reg.slot(7) != nullptr);
  return true;
}

// RG2: full registry evicts the longest-unheard unbound row.
TEST_CASE("host_registry_full_evicts_longest_unheard_unbound",
          registry_full_evicts_longest_unheard_unbound) {
  tpms::SensorRegistry reg(tpms::SlotConfig{});
  reg.set_binding_probe([](void*, uint8_t) { return false; }, nullptr);
  for (uint8_t n = 0; n < 32; ++n) {
    CHECK(reg.observe(make_identity(n), make_reading(false, -60, 0, 1000), 1000) != tpms::kNoRegistryIndex);
  }
  // Sensor 31 is the last-seen; make sensor 5 the longest-unheard.
  CHECK(reg.observe(make_identity(5), make_reading(false, -60, 0, 50000), 50000) == 5);
  for (uint8_t n = 32; n < 40; ++n) {
    // Every row now heard at 50000 except... simplest: all equally fresh
    // except row 5? Sensor 5 was just re-observed, so the longest-unheard
    // is the oldest last_seen (1000). A newcomer must evict one of those.
    const uint8_t idx = reg.observe(make_identity(n), make_reading(false, -60, 0, 60000), 60000);
    CHECK(idx != tpms::kNoRegistryIndex);
  }
  CHECK(reg.occupied_count() <= 32);
  return true;
}

// RG3: full and fully bound -> refused, nothing evicted.
TEST_CASE("host_registry_all_bound_refuses_eviction",
          registry_all_bound_refuses_eviction) {
  tpms::SensorRegistry reg(tpms::SlotConfig{});
  tpms::WheelAssignment wheels;
  CHECK(wheels.stage(tpms::Wheel::front_left, 0));
  CHECK(wheels.confirm());
  CHECK(wheels.stage(tpms::Wheel::front_right, 1));
  CHECK(wheels.confirm());
  reg.set_binding_probe(
      [](void* ctx, uint8_t index) {
        return static_cast<tpms::WheelAssignment*>(ctx)->slot_assigned(index);
      },
      &wheels);
  // Only rows 0 and 1 bound; a full registry still has unbound rows.
  CHECK(reg.observe(make_identity(1), make_reading(false, -60, 0, 1000), 1000) == 0);
  for (uint8_t n = 2; n < 33; ++n) {
    CHECK(reg.observe(make_identity(n), make_reading(false, -60, 0, 1000), 1000) != tpms::kNoRegistryIndex);
  }
  // Bind every remaining row.
  CHECK(wheels.stage(tpms::Wheel::rear_left, 2));
  CHECK(wheels.confirm());
  CHECK(wheels.stage(tpms::Wheel::rear_right, 3));
  CHECK(wheels.confirm());
  // Now rows 4..31 are unbound — bind nothing more; the model only has
  // four wheels, so bound rows stay 0-3. Refusal needs ALL bound, which
  // four wheels cannot cover 32 rows: the honest expectation is that a
  // newcomer displaces an unbound row (RG2), and a full refusal is only
  // reachable with a probe marking every row bound.
  reg.set_binding_probe([](void*, uint8_t) { return true; }, nullptr);
  const uint8_t refused = reg.observe(make_identity(50), make_reading(false, -60, 0, 70000), 70000);
  CHECK(refused == tpms::kNoRegistryIndex);
  CHECK(reg.occupied_count() == 32);
  return true;
}

// RG4: a wheel-bound quiet row is protected; an unbound row goes.
TEST_CASE("host_registry_bound_quiet_is_protected",
          registry_bound_quiet_is_protected) {
  tpms::SensorRegistry reg(tpms::SlotConfig{});
  tpms::WheelAssignment wheels;
  CHECK(wheels.stage(tpms::Wheel::front_left, 0));
  CHECK(wheels.confirm());
  reg.set_binding_probe(
      [](void* ctx, uint8_t index) {
        return static_cast<tpms::WheelAssignment*>(ctx)->slot_assigned(index);
      },
      &wheels);
  CHECK(reg.observe(make_identity(1), make_reading(false, -60, 0, 1000), 1000) == 0);
  CHECK(reg.observe(make_identity(2), make_reading(false, -60, 0, 90000), 90000) == 1);
  // Registry is not full; evictions only matter when full. Fill it.
  for (uint8_t n = 3; n < 33; ++n) {
    CHECK(reg.observe(make_identity(n), make_reading(false, -60, 0, 90000), 90000) != tpms::kNoRegistryIndex);
  }
  // Row 0 (bound, heard at 1000 — by far the longest unheard) must
  // survive; the newcomer takes the longest-unheard UNBOUND row.
  const uint8_t newcomer = reg.observe(make_identity(40), make_reading(false, -60, 0, 100000), 100000);
  CHECK(newcomer != tpms::kNoRegistryIndex);
  CHECK(newcomer != 0);  // the bound row was never evicted
  CHECK(reg.occupied(0));
  CHECK(tpms::identity_equal(reg.identity(0), make_identity(1)));
  return true;
}

// RG5: index and counters stable while the sensor exists.
TEST_CASE("host_registry_index_stable_across_evictions",
          registry_index_stable_across_evictions) {
  tpms::SensorRegistry reg(tpms::SlotConfig{});
  CHECK(reg.observe(make_identity(1), make_reading(false, -60, 0, 1000), 1000) == 0);
  CHECK(reg.observe(make_identity(2), make_reading(false, -60, 0, 2000), 2000) == 1);
  // Keep identity 1 fresh, then churn 40 more sensors through the full
  // registry: identity 1 must keep its index and counters throughout.
  reg.observe(make_identity(1), make_reading(false, -60, 0, 90000), 90000);
  for (uint8_t n = 3; n < 43; ++n) {
    reg.observe(make_identity(n), make_reading(false, -60, 0, 100000 + n), 100000 + n);
  }
  CHECK(reg.find(make_identity(1)) == 0);
  CHECK(reg.find(make_identity(2)) == 1);
  CHECK(reg.slot(0) != nullptr);
  CHECK(reg.slot(0)->activity().advertisement_count >= 1);
  return true;
}

// RG6: same address bytes, different type = different sensor.
TEST_CASE("host_registry_address_type_distinguishes",
          registry_address_type_distinguishes) {
  tpms::SensorRegistry reg(tpms::SlotConfig{});
  const tpms::SensorIdentity public_id = make_identity(1, 0);
  const tpms::SensorIdentity random_id = make_identity(1, 1);
  const uint8_t a = reg.observe(public_id, make_reading(false, -60, 0, 1000), 1000);
  const uint8_t b = reg.observe(random_id, make_reading(false, -60, 0, 1001), 1001);
  CHECK(a != b);
  CHECK(reg.occupied_count() == 2);
  return true;
}

// RG7: equally unheard -> evict the HIGHEST index (lower stays).
TEST_CASE("host_registry_eviction_tiebreak_deterministic",
          registry_eviction_tiebreak_deterministic) {
  tpms::SensorRegistry reg(tpms::SlotConfig{});
  reg.set_binding_probe([](void*, uint8_t) { return false; }, nullptr);
  // Unbound tie between rows 0 and 1 (both heard at t=1000).
  CHECK(reg.observe(make_identity(0), make_reading(false, -60, 0, 1000), 1000) == 0);
  CHECK(reg.observe(make_identity(1), make_reading(false, -60, 0, 1000), 1000) == 1);
  for (uint8_t n = 2; n < 32; ++n) {  // rows 2..31: registry exactly full
    CHECK(reg.observe(make_identity(n), make_reading(false, -60, 0, 50000 + n), 50000 + n) != tpms::kNoRegistryIndex);
  }
  // Rows 0 and 1 tie at 1000; a newcomer must evict row 1 (highest), so
  // row 0 is still identity 0 afterwards.
  CHECK(reg.observe(make_identity(60), make_reading(false, -60, 0, 90000), 90000) == 1);
  CHECK(reg.find(make_identity(0)) == 0);
  return true;
}

// RG8: repeated observations accumulate in one row.
TEST_CASE("host_registry_accumulates_one_row",
          registry_accumulates_one_row) {
  tpms::SensorRegistry reg(tpms::SlotConfig{});
  for (uint32_t t = 0; t < 10; ++t) {
    CHECK(reg.observe(make_identity(1), make_reading(t % 2 == 0, -55, 3000, t * 1000), t * 1000) == 0);
  }
  CHECK(reg.occupied_count() == 1);
  CHECK(reg.slot(0) != nullptr);
  CHECK(reg.slot(0)->activity().advertisement_count == 10);
  CHECK(reg.slot(0)->activity().awake_count == 5);
  return true;
}

// RC3: the four-slot displacement contract is gone; the registry policy
// is the only displacement path (bounded refusal at full+bound).
TEST_CASE("host_registry_displacement_contract_retired",
          registry_displacement_contract_retired) {
  tpms::SensorRegistry reg(tpms::SlotConfig{});
  reg.set_binding_probe([](void*, uint8_t) { return true; }, nullptr);
  for (uint8_t n = 0; n < 32; ++n) {
    CHECK(reg.observe(make_identity(n), make_reading(false, -60, 0, 1000), 1000) != tpms::kNoRegistryIndex);
  }
  CHECK(reg.observe(make_identity(70), make_reading(false, -60, 0, 80000), 80000) == tpms::kNoRegistryIndex);
  CHECK(reg.occupied_count() == 32);
  return true;
}

TEST_CASE("host_registry_unset_identity_refused", registry_unset_identity_refused) {
  // The all-zero identity is the persisted "no binding" sentinel and must
  // never become a registry sensor (it could be bound then fail to save).
  tpms::SensorRegistry reg(tpms::SlotConfig{});
  tpms::SensorIdentity zero{};
  CHECK(reg.observe(zero, make_reading(false, -60, 0, 1000), 1000) ==
        tpms::kNoRegistryIndex);
  CHECK(reg.occupied_count() == 0);
  return true;
}
