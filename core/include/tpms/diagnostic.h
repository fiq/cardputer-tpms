// TPMS diagnostic TPWheelUnitInfo decode — frozen contract (T1).
//
// Schema round-trip against the pinned gist revision (CON-001):
//   message TPWheelUnitInfo {
//     bytes TIAppCRC = 1;
//     bytes MLXAppCRC = 2;
//     uint32 batteryVoltage_mV = 3;
//   }
//
// DEFERRED EVIDENCE ONLY. There is no live GATT path in this codebase: these
// bytes are synthetic samples encoded from the gist schema. The real reply's
// VCSEC framing, signing and encryption are unknown.
#pragma once

#include <cstddef>
#include <cstdint>

namespace tpms {

constexpr size_t kWheelUnitInfoMaxBytes = 64;

struct WheelUnitInfo {
  bool ok;                     // false when the bytes are not a valid message
  bool has_battery;            // field 3 present
  uint32_t battery_mv;         // valid iff has_battery
  bool has_ti_crc;             // field 1 present
  bool has_mlx_crc;            // field 2 present
  uint8_t ti_crc_len;          // valid iff has_ti_crc
  uint8_t mlx_crc_len;         // valid iff has_mlx_crc
  uint8_t ti_crc[kWheelUnitInfoMaxBytes];
  uint8_t mlx_crc[kWheelUnitInfoMaxBytes];
  const char* reject_reason;  // nullptr when ok
};

// Decode a TPWheelUnitInfo protobuf message (tag-length-value, proto3 wire
// format) from bytes. Truncated messages, unknown wire types or a missing
// battery field are reported through has_battery=false and reject_reason,
// never as a numeric value.
WheelUnitInfo decode_wheel_unit_info(const uint8_t* bytes, size_t len);

// Encode a synthetic TPWheelUnitInfo from field values, for fixtures and
// round-trip tests only. Returns the encoded length or 0 on overflow.
size_t encode_wheel_unit_info(uint32_t battery_mv, const uint8_t* ti_crc,
                              size_t ti_len, const uint8_t* mlx_crc,
                              size_t mlx_len, uint8_t* out, size_t cap);

}  // namespace tpms
