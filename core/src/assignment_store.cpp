// TPMS wheel-assignment persistence — implementation of assignment_store.h.
#include "tpms/assignment_store.h"

#include <cstring>

namespace tpms {
namespace {

const uint8_t kMagic[4] = {'T', 'P', 'A', 'S'};
constexpr size_t kHeaderLen = 6;   // magic(4) + version(1) + count(1)
constexpr size_t kCrcLen = 4;
constexpr size_t kEntryLen = 8;    // wheel(1) + type(1) + addr(6)

}  // namespace

uint32_t assignment_crc32(const uint8_t* data, size_t len) {
  uint32_t crc = 0xFFFFFFFFu;
  for (size_t i = 0; i < len; ++i) {
    crc ^= data[i];
    for (uint8_t bit = 0; bit < 8; ++bit) {
      crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
  }
  return ~crc;
}

size_t encode_assignments(const WheelBinding* bindings, uint8_t count,
                          uint8_t* out, size_t cap) {
  if (out == nullptr || bindings == nullptr || count > kMaxBindings ||
      cap < kHeaderLen + count * kEntryLen + kCrcLen) {
    return 0;
  }
  for (uint8_t i = 0; i < count; ++i) {
    if (bindings[i].wheel == Wheel::unassigned ||
        !identity_is_set(bindings[i].identity)) {
      return 0;
    }
  }
  // Defensive: keep the FIRST occurrence of each wheel and identity.
  WheelBinding clean[kMaxBindings];
  uint8_t clean_count = 0;
  for (uint8_t i = 0; i < count; ++i) {
    bool dup = false;
    for (uint8_t j = 0; j < clean_count && !dup; ++j) {
      dup = clean[j].wheel == bindings[i].wheel ||
            identity_equal(clean[j].identity, bindings[i].identity);
    }
    if (!dup) {
      clean[clean_count++] = bindings[i];
    }
  }
  count = clean_count;

  const size_t total = kHeaderLen + count * kEntryLen + kCrcLen;
  std::memset(out, 0, total);
  std::memcpy(out, kMagic, 4);
  out[4] = kAssignmentRecordVersion;
  out[5] = count;
  for (uint8_t i = 0; i < count; ++i) {
    uint8_t* e = out + kHeaderLen + i * kEntryLen;
    e[0] = static_cast<uint8_t>(wheel_index(bindings[i].wheel) + 1);
    e[1] = bindings[i].identity.type;
    std::memcpy(e + 2, bindings[i].identity.addr, 6);
  }
  const uint32_t crc = assignment_crc32(out + 4, total - kCrcLen - 4);
  out[total - 4] = static_cast<uint8_t>(crc & 0xFF);
  out[total - 3] = static_cast<uint8_t>((crc >> 8) & 0xFF);
  out[total - 2] = static_cast<uint8_t>((crc >> 16) & 0xFF);
  out[total - 1] = static_cast<uint8_t>((crc >> 24) & 0xFF);
  return total;
}

LoadResult decode_assignments(const uint8_t* data, size_t len) {
  LoadResult result{};
  if (data == nullptr || len < kHeaderLen + kCrcLen ||
      std::memcmp(data, kMagic, 4) != 0) {
    return result;  // absent or unrecognised: defaults
  }
  if (data[4] != kAssignmentRecordVersion) {
    return result;  // unknown version: defaults (no speculative parsing)
  }
  const size_t count = data[5];
  if (count > kMaxBindings) {
    return result;  // count beyond capacity: reject the whole record
  }
  if (len != kHeaderLen + count * kEntryLen + kCrcLen) {
    return result;  // truncated or oversized
  }
  const size_t crc_offset = kHeaderLen + count * kEntryLen;
  uint32_t stored = 0;
  stored |= static_cast<uint32_t>(data[crc_offset]);
  stored |= static_cast<uint32_t>(data[crc_offset + 1]) << 8;
  stored |= static_cast<uint32_t>(data[crc_offset + 2]) << 16;
  stored |= static_cast<uint32_t>(data[crc_offset + 3]) << 24;
  if (assignment_crc32(data + 4, crc_offset - 4) != stored) {
    return result;  // corruption: defaults, never partial trust
  }
  for (size_t i = 0; i < count; ++i) {
    const uint8_t* e = data + kHeaderLen + i * kEntryLen;
    const uint8_t wheel_raw = e[0];
    if (wheel_raw < 1 || wheel_raw > kWheelCount) {
      continue;  // drop invalid entry, keep the valid rest
    }
    SensorIdentity identity{};
    std::memcpy(identity.addr, e + 2, 6);
    identity.type = e[1];  // opaque: any byte value is accepted
    static const uint8_t kZeroAddr[6] = {0, 0, 0, 0, 0, 0};
    if (std::memcmp(identity.addr, kZeroAddr, 6) == 0) {
      continue;  // malformed MAC: drop this entry only
    }
    // Deterministic duplicates: first occurrence wins.
    const Wheel wheel = static_cast<Wheel>(wheel_raw);
    bool dup = false;
    for (uint8_t j = 0; j < result.binding_count && !dup; ++j) {
      dup = result.bindings[j].wheel == wheel ||
            identity_equal(result.bindings[j].identity, identity);
    }
    if (dup) {
      continue;
    }
    result.bindings[result.binding_count].wheel = wheel;
    result.bindings[result.binding_count].identity = identity;
    ++result.binding_count;
  }
  result.ok = true;
  return result;
}

LoadResult load_assignments(StorageAdapter& storage) {
  uint8_t buf[kAssignmentRecordMaxBytes];
  size_t len = 0;
  if (!storage.read(buf, sizeof(buf), &len)) {
    return LoadResult{};  // nothing stored yet: defaults
  }
  return decode_assignments(buf, len);
}

bool save_assignments(StorageAdapter& storage, const WheelBinding* bindings,
                      uint8_t count) {
  uint8_t buf[kAssignmentRecordMaxBytes];
  const size_t len = encode_assignments(bindings, count, buf, sizeof(buf));
  if (len == 0) {
    return false;
  }
  return storage.write(buf, len);
}

}  // namespace tpms
