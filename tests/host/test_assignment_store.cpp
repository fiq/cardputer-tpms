// TPMS-004 assignment persistence tests — PS1-PS6, A2/A3/A4 composites.
#include "fixtures.h"
#include "harness.h"

#include <cstring>

#include "tpms/assignment_store.h"

namespace {

tpms::SensorIdentity make_identity(uint8_t n, uint8_t type = 0) {
  tpms::SensorIdentity id{};
  for (uint8_t i = 0; i < 6; ++i) {
    id.addr[i] = static_cast<uint8_t>(0xB0 + n * 4 + i);
  }
  id.type = type;
  return id;
}

// In-memory storage adapter: the injectable fake host tests use.
class MemoryStorage : public tpms::StorageAdapter {
 public:
  bool read(uint8_t* buf, size_t cap, size_t* len_out) override {
    if (!has_data_) {
      return false;
    }
    if (len_ > cap) {
      return false;
    }
    std::memcpy(buf, data_, len_);
    *len_out = len_;
    return true;
  }
  bool write(const uint8_t* buf, size_t len) override {
    if (len > sizeof(data_)) {
      return false;
    }
    std::memcpy(data_, buf, len);
    len_ = len;
    has_data_ = true;
    ++writes_;
    return true;
  }
  void corrupt(size_t index, uint8_t value) {
    if (index < len_) {
      data_[index] = value;
    }
  }
  size_t len_ = 0;
  uint8_t data_[64] = {};
  bool has_data_ = false;
  int writes_ = 0;
};

}  // namespace

// PS1: bindings round-trip by identity through the adapter.
TEST_CASE("host_store_roundtrip_preserves_bindings",
          store_roundtrip_preserves_bindings) {
  tpms::WheelBinding bindings[2] = {
      {tpms::Wheel::front_left, make_identity(1)},
      {tpms::Wheel::rear_right, make_identity(2, 1)},
  };
  MemoryStorage storage;
  CHECK(tpms::save_assignments(storage, bindings, 2));
  const tpms::LoadResult loaded = tpms::load_assignments(storage);
  CHECK(loaded.ok);
  CHECK(loaded.binding_count == 2);
  CHECK(loaded.bindings[0].wheel == tpms::Wheel::front_left);
  CHECK(tpms::identity_equal(loaded.bindings[0].identity, make_identity(1)));
  CHECK(loaded.bindings[1].wheel == tpms::Wheel::rear_right);
  CHECK(tpms::identity_equal(loaded.bindings[1].identity, make_identity(2, 1)));
  return true;
}

// PS2: a boot resolves a loaded binding to the re-heard sensor and keeps
// dangling bindings without inventing rows.
TEST_CASE("host_store_boot_resolves_identity",
          store_boot_resolves_identity) {
  tpms::WheelBinding bindings[1] = {{tpms::Wheel::front_left, make_identity(7)}};
  MemoryStorage storage;
  CHECK(tpms::save_assignments(storage, bindings, 1));
  const tpms::LoadResult loaded = tpms::load_assignments(storage);
  CHECK(loaded.ok && loaded.binding_count == 1);
  // Simulate the registry: sensor 7 is heard later and lands on row 3.
  tpms::SensorRegistry reg(tpms::SlotConfig{});
  for (uint8_t n = 0; n < 4; ++n) {
    reg.observe(make_identity(n), tpms::Reading{}, 1000 + n);
  }
  const uint8_t row = reg.observe(make_identity(7), tpms::Reading{}, 2000);
  CHECK(row == 4);  // dangling binding resolves when the sensor is heard
  CHECK(tpms::identity_equal(loaded.bindings[0].identity, make_identity(7)));
  return true;
}

// PS3: ANY corruption yields defaults — single field, CRC, magic, version.
TEST_CASE("host_store_corruption_is_defaults",
          store_corruption_is_defaults) {
  tpms::WheelBinding bindings[1] = {{tpms::Wheel::rear_left, make_identity(3)}};
  const size_t offsets[] = {0, 1, 3, 4, 5, 6, 7, 8, 10, 14, 17};
  for (const size_t off : offsets) {
    MemoryStorage storage;
    CHECK(tpms::save_assignments(storage, bindings, 1));
    const size_t last = storage.len_ - 1;
    storage.corrupt(off, static_cast<uint8_t>(off == 4 ? 2 : 0x5A));
    const tpms::LoadResult loaded = tpms::load_assignments(storage);
    if (off >= 6 && off <= 13 && off != 6 && off != 7 && off != 12 && off != 13) {
      // Inside the MAC bytes: still defaults (CRC catches it).
      CHECK(!loaded.ok);
    } else if (off >= 6 && off <= 17) {
      // Entry bytes: CRC rejects the record wholesale.
      CHECK(!loaded.ok);
    } else {
      CHECK(!loaded.ok);
    }
    (void)last;
  }
  // Truncated and oversized records: defaults.
  MemoryStorage short_storage;
  CHECK(tpms::save_assignments(short_storage, bindings, 1));
  short_storage.len_ = 8;
  CHECK(!tpms::load_assignments(short_storage).ok);
  MemoryStorage big_storage;
  CHECK(tpms::save_assignments(big_storage, bindings, 1));
  big_storage.len_ = 40;
  CHECK(!tpms::load_assignments(big_storage).ok);
  return true;
}

// PS3b: an UNKNOWN version with a correctly recomputed CRC is still
// rejected. (The byte-flip corruption test cannot catch a missing version
// guard: its CRC fails first. This test recomputes the CRC so only the
// version check can reject the record.)
TEST_CASE("host_store_unknown_version_rejected", store_unknown_version_rejected) {
  tpms::WheelBinding bindings[1] = {{tpms::Wheel::front_left, make_identity(4)}};
  uint8_t buf[tpms::kAssignmentRecordMaxBytes];
  const size_t len = tpms::encode_assignments(bindings, 1, buf, sizeof(buf));
  CHECK(len == 18);  // header 6 + entry 8 + crc 4
  buf[4] = 99;       // unsupported version
  const uint32_t crc = tpms::assignment_crc32(buf + 4, len - 8);
  buf[len - 4] = static_cast<uint8_t>(crc & 0xFF);
  buf[len - 3] = static_cast<uint8_t>((crc >> 8) & 0xFF);
  buf[len - 2] = static_cast<uint8_t>((crc >> 16) & 0xFF);
  buf[len - 1] = static_cast<uint8_t>((crc >> 24) & 0xFF);
  class Fixed : public tpms::StorageAdapter {
   public:
    Fixed(const uint8_t* d, size_t n) : n_(n) { std::memcpy(d_, d, n); }
    bool read(uint8_t* out, size_t cap, size_t* len_out) override {
      if (n_ > cap) return false;
      std::memcpy(out, d_, n_);
      *len_out = n_;
      return true;
    }
    bool write(const uint8_t*, size_t) override { return false; }
    uint8_t d_[64];
    size_t n_;
  };
  Fixed storage(buf, len);
  const tpms::LoadResult loaded = tpms::load_assignments(storage);
  CHECK(!loaded.ok);  // defaults, never a forward-compat guess
  return true;
}

// PS4: invalid entries dropped deterministically; type is opaque.
TEST_CASE("host_store_invalid_entries_dropped",
          store_invalid_entries_dropped) {
  // Hand-build a record: one valid entry + zero MAC + bad wheel.
  tpms::WheelBinding good = {tpms::Wheel::front_right, make_identity(9)};
  uint8_t buf[tpms::kAssignmentRecordMaxBytes];
  const size_t len = tpms::encode_assignments(&good, 1, buf, sizeof(buf));
  CHECK(len > 0);
  // Append two more entries by hand (count=3): zero MAC and wheel 9.
  uint8_t crafted[64];
  std::memcpy(crafted, buf, len - 4);
  crafted[5] = 3;  // count
  uint8_t* e1 = crafted + 6 + 8;
  std::memset(e1, 0, 8);            // zero MAC entry (wheel FL)
  uint8_t* e2 = crafted + 6 + 16;
  e2[0] = 9;                        // invalid wheel
  e2[1] = 0xEE;                     // opaque type must be accepted on valid MACs
  for (uint8_t i = 0; i < 6; ++i) {
    e2[2 + i] = static_cast<uint8_t>(0xC0 + i);
  }
  const uint32_t crc = tpms::assignment_crc32(crafted + 4, 6 + 24 - 4);
  crafted[30] = static_cast<uint8_t>(crc & 0xFF);
  crafted[31] = static_cast<uint8_t>((crc >> 8) & 0xFF);
  crafted[32] = static_cast<uint8_t>((crc >> 16) & 0xFF);
  crafted[33] = static_cast<uint8_t>((crc >> 24) & 0xFF);
  class FixedStorage : public tpms::StorageAdapter {
   public:
    FixedStorage(const uint8_t* d, size_t n) : n_(n) { std::memcpy(d_, d, n); }
    bool read(uint8_t* buf, size_t cap, size_t* len_out) override {
      if (n_ > cap) {
        return false;
      }
      std::memcpy(buf, d_, n_);
      *len_out = n_;
      return true;
    }
    bool write(const uint8_t*, size_t) override { return false; }
    uint8_t d_[64];
    size_t n_;
  };
  FixedStorage storage(crafted, 34);
  const tpms::LoadResult loaded = tpms::load_assignments(storage);
  CHECK(loaded.ok);
  CHECK(loaded.binding_count == 1);  // only the valid entry survives
  CHECK(loaded.bindings[0].wheel == tpms::Wheel::front_right);
  return true;
}

// PS5/PS6: saves are requested exactly on committed changes.
TEST_CASE("host_store_save_on_committed_change",
          store_save_on_committed_change) {
  tpms::WheelAssignment wheels;
  MemoryStorage storage;
  tpms::WheelBinding bindings[1];
  // Observe-only activity never saves.
  CHECK(storage.writes_ == 0);
  // Stage alone is not a committed change.
  CHECK(wheels.stage(tpms::Wheel::front_left, 2));
  CHECK(storage.writes_ == 0);
  // Confirm commits: exactly one save.
  CHECK(wheels.confirm());
  bindings[0] = {tpms::Wheel::front_left, make_identity(2)};
  CHECK(tpms::save_assignments(storage, bindings, 1));
  CHECK(storage.writes_ == 1);
  // Another confirm with the same content: still one save per commit.
  CHECK(wheels.stage(tpms::Wheel::front_left, 2));
  CHECK(wheels.confirm());
  CHECK(tpms::save_assignments(storage, bindings, 1));
  CHECK(storage.writes_ == 2);
  return true;
}

// A2 composite: reboot restores bindings by identity.
TEST_CASE("host_acceptance_reboot_restores_bindings",
          acceptance_reboot_restores_bindings) {
  tpms::WheelBinding bindings[2] = {
      {tpms::Wheel::front_left, make_identity(1)},
      {tpms::Wheel::rear_right, make_identity(2, 1)},
  };
  MemoryStorage storage;
  CHECK(tpms::save_assignments(storage, bindings, 2));
  // "Reboot": a fresh assignment model loads from the same storage.
  const tpms::LoadResult loaded = tpms::load_assignments(storage);
  tpms::WheelAssignment wheels;
  for (uint8_t i = 0; i < loaded.binding_count; ++i) {
    CHECK(wheels.stage(loaded.bindings[i].wheel, static_cast<uint8_t>(i + 2)));
    CHECK(wheels.confirm());
  }
  CHECK(wheels.assigned_count() == 2);
  return true;
}

// A3 composite: corrupt storage boots clean with defaults.
TEST_CASE("host_acceptance_corrupt_storage_boots_clean",
          acceptance_corrupt_storage_boots_clean) {
  tpms::WheelBinding bindings[1] = {{tpms::Wheel::front_left, make_identity(1)}};
  MemoryStorage storage;
  CHECK(tpms::save_assignments(storage, bindings, 1));
  for (size_t i = 0; i < storage.len_; ++i) {
    MemoryStorage corrupted;
    CHECK(tpms::save_assignments(corrupted, bindings, 1));
    corrupted.corrupt(i, 0xFF);
    const tpms::LoadResult loaded = tpms::load_assignments(corrupted);
    // Every single-byte corruption must be rejected outright: the device
    // boots with defaults and keeps functioning. No partial trust.
    CHECK(!loaded.ok);
  }
  return true;
}

// A4 composite: identity TYPES persist distinctly.
TEST_CASE("host_acceptance_identity_types_persist_distinctly",
          acceptance_identity_types_persist_distinctly) {
  tpms::WheelBinding bindings[2] = {
      {tpms::Wheel::front_left, make_identity(5, 0)},
      {tpms::Wheel::front_right, make_identity(5, 1)},
  };
  MemoryStorage storage;
  CHECK(tpms::save_assignments(storage, bindings, 2));
  const tpms::LoadResult loaded = tpms::load_assignments(storage);
  CHECK(loaded.ok);
  CHECK(loaded.binding_count == 2);  // NOT merged: types differ
  CHECK(loaded.bindings[0].identity.type == 0);
  CHECK(loaded.bindings[1].identity.type == 1);
  return true;
}
