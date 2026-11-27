// TPWheelUnitInfo protobuf round-trip — implementation of diagnostic.h.
//
// Hand-written proto3 wire format for the gist schema:
//   bytes TIAppCRC = 1; bytes MLXAppCRC = 2; uint32 batteryVoltage_mV = 3;
// DEFERRED EVIDENCE ONLY: no live GATT path exists here.
#include "tpms/diagnostic.h"

namespace tpms {
namespace {

constexpr uint8_t kTagTiCrc = 0x0A;   // field 1, wire type 2
constexpr uint8_t kTagMlxCrc = 0x12;  // field 2, wire type 2
constexpr uint8_t kTagBattery = 0x18;  // field 3, wire type 0

bool read_varint(const uint8_t* bytes, size_t len, size_t* index,
                 uint64_t* value) {
  uint64_t result = 0;
  uint32_t shift = 0;
  size_t i = *index;
  while (i < len) {
    const uint8_t byte = bytes[i++];
    result |= static_cast<uint64_t>(byte & 0x7FU) << shift;
    if ((byte & 0x80U) == 0) {
      *index = i;
      *value = result;
      return true;
    }
    shift += 7;
    if (shift > 63) {
      return false;  // runaway varint
    }
  }
  return false;
}

size_t write_varint(uint64_t value, uint8_t* out, size_t cap) {
  size_t written = 0;
  do {
    if (written >= cap) {
      return 0;
    }
    uint8_t byte = static_cast<uint8_t>(value & 0x7FU);
    value >>= 7;
    if (value != 0) {
      byte |= 0x80U;
    }
    out[written++] = byte;
  } while (value != 0);
  return written;
}

WheelUnitInfo reject(const char* reason) {
  WheelUnitInfo info{};
  info.ok = false;
  info.reject_reason = reason;
  return info;
}

}  // namespace

WheelUnitInfo decode_wheel_unit_info(const uint8_t* bytes, size_t len) {
  WheelUnitInfo info{};
  info.ok = true;
  size_t i = 0;
  while (i < len) {
    uint64_t key = 0;
    if (!read_varint(bytes, len, &i, &key)) {
      return reject("truncated message");
    }
    const uint8_t field_number = static_cast<uint8_t>(key >> 3);
    const uint8_t wire_type = static_cast<uint8_t>(key & 0x07U);
    if (field_number == 0) {
      return reject("invalid field number");
    }
    if (wire_type == 0) {
      uint64_t value = 0;
      if (!read_varint(bytes, len, &i, &value)) {
        return reject("truncated varint");
      }
      if (field_number == 3) {
        if (value > 0xFFFFFFFFULL) {
          return reject("battery field overflow");
        }
        info.has_battery = true;
        info.battery_mv = static_cast<uint32_t>(value);
      }
    } else if (wire_type == 2) {
      uint64_t length = 0;
      if (!read_varint(bytes, len, &i, &length)) {
        return reject("truncated length");
      }
      if (length > len - i) {
        return reject("truncated message");
      }
      if (field_number == 1 || field_number == 2) {
        if (length > kWheelUnitInfoMaxBytes) {
          return reject("crc field too long");
        }
        uint8_t* target = field_number == 1 ? info.ti_crc : info.mlx_crc;
        for (size_t j = 0; j < length; ++j) {
          target[j] = bytes[i + j];
        }
        if (field_number == 1) {
          info.has_ti_crc = true;
          info.ti_crc_len = static_cast<uint8_t>(length);
        } else {
          info.has_mlx_crc = true;
          info.mlx_crc_len = static_cast<uint8_t>(length);
        }
      }
      i += static_cast<size_t>(length);
    } else if (wire_type == 1) {
      if (len - i < 8) {
        return reject("truncated message");
      }
      i += 8;
    } else if (wire_type == 5) {
      if (len - i < 4) {
        return reject("truncated message");
      }
      i += 4;
    } else {
      return reject("unsupported wire type");
    }
  }

  if (!info.has_battery) {
    info.ok = false;
    info.reject_reason = "missing battery field";
    return info;
  }
  info.ok = true;
  info.reject_reason = nullptr;
  return info;
}

size_t encode_wheel_unit_info(uint32_t battery_mv, const uint8_t* ti_crc,
                              size_t ti_len, const uint8_t* mlx_crc,
                              size_t mlx_len, uint8_t* out, size_t cap) {
  if (out == nullptr) {
    return 0;
  }
  if (ti_len > kWheelUnitInfoMaxBytes || mlx_len > kWheelUnitInfoMaxBytes) {
    return 0;
  }
  if ((ti_len > 0 && ti_crc == nullptr) || (mlx_len > 0 && mlx_crc == nullptr)) {
    return 0;
  }

  size_t offset = 0;
  auto put = [&](uint8_t byte) -> bool {
    if (offset >= cap) {
      return false;
    }
    out[offset++] = byte;
    return true;
  };
  auto put_bytes = [&](const uint8_t* src, size_t n) -> bool {
    if (n > cap - offset) {
      return false;
    }
    for (size_t j = 0; j < n; ++j) {
      out[offset++] = src[j];
    }
    return true;
  };

  if (ti_len > 0) {
    if (!put(kTagTiCrc) || !put(static_cast<uint8_t>(ti_len)) ||
        !put_bytes(ti_crc, ti_len)) {
      return 0;
    }
  }
  if (mlx_len > 0) {
    if (!put(kTagMlxCrc) || !put(static_cast<uint8_t>(mlx_len)) ||
        !put_bytes(mlx_crc, mlx_len)) {
      return 0;
    }
  }
  uint8_t varint[10];
  const size_t varint_len = write_varint(battery_mv, varint, sizeof(varint));
  if (varint_len == 0) {
    return 0;
  }
  if (!put(kTagBattery) || !put_bytes(varint, varint_len)) {
    return 0;
  }
  return offset;
}

}  // namespace tpms
