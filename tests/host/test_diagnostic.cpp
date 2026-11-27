// Acceptance tests S15 and S16 for the diagnostic protobuf round-trip.
#include <cstdint>
#include <vector>

#include "harness.h"
#include "tpms/diagnostic.h"

TEST_CASE("host/diagnostic_wheel_unit_info_round_trips_gist_schema",
          diagnostic_wheel_unit_info_round_trips) {
  // S15: synthetic message from the gist schema, batteryVoltage_mV 3011.
  const uint8_t ti_crc[] = {0xAA, 0xBB, 0xCC};
  const uint8_t mlx_crc[] = {0x11, 0x22};
  uint8_t encoded[tpms::kWheelUnitInfoMaxBytes]{};

  const size_t length = tpms::encode_wheel_unit_info(
      3011, ti_crc, sizeof(ti_crc), mlx_crc, sizeof(mlx_crc), encoded,
      sizeof(encoded));
  CHECK(length > 0);

  // Exact proto3 wire form: field 1 (0A), field 2 (12), field 3 varint (18).
  const std::vector<uint8_t> expected = {0x0A, 0x03, 0xAA, 0xBB, 0xCC,
                                         0x12, 0x02, 0x11, 0x22,
                                         0x18, 0xC3, 0x17};
  CHECK(length == expected.size());
  for (size_t i = 0; i < expected.size(); ++i) {
    CHECK(encoded[i] == expected[i]);
  }

  const tpms::WheelUnitInfo info =
      tpms::decode_wheel_unit_info(encoded, length);
  CHECK(info.ok);
  CHECK(info.reject_reason == nullptr);
  CHECK(info.has_battery);
  CHECK(info.battery_mv == 3011);
  CHECK_NEAR(info.battery_mv / 1000.0, 3.011, 1e-9);
  CHECK(info.has_ti_crc);
  CHECK(info.has_mlx_crc);
  CHECK(info.ti_crc_len == 3);
  CHECK(info.mlx_crc_len == 2);
  CHECK(info.ti_crc[0] == 0xAA && info.ti_crc[1] == 0xBB &&
        info.ti_crc[2] == 0xCC);
  CHECK(info.mlx_crc[0] == 0x11 && info.mlx_crc[1] == 0x22);
  return true;
}

TEST_CASE("host/diagnostic_wheel_unit_info_rejects_truncated",
          diagnostic_wheel_unit_info_rejects_truncated) {
  // S16a: truncated varint in the battery field.
  const uint8_t ti_crc[] = {0xAA};
  uint8_t encoded[tpms::kWheelUnitInfoMaxBytes]{};
  const size_t length =
      tpms::encode_wheel_unit_info(3011, ti_crc, 1, nullptr, 0, encoded,
                                   sizeof(encoded));
  CHECK(length >= 2);
  tpms::WheelUnitInfo info =
      tpms::decode_wheel_unit_info(encoded, length - 1);
  CHECK(!info.ok);
  CHECK(!info.has_battery);
  CHECK(info.reject_reason != nullptr);

  // S16b: no field 3 at all -> has_battery false with a reason, no value.
  const uint8_t no_battery[] = {0x0A, 0x01, 0xAA};
  info = tpms::decode_wheel_unit_info(no_battery, sizeof(no_battery));
  CHECK(!info.ok);
  CHECK(!info.has_battery);
  CHECK(info.reject_reason != nullptr);
  CHECK(info.battery_mv == 0);

  // S16c: length-delimited field runs past the buffer.
  const uint8_t overrun[] = {0x12, 0x05, 0x01};
  info = tpms::decode_wheel_unit_info(overrun, sizeof(overrun));
  CHECK(!info.ok);
  CHECK(!info.has_battery);
  CHECK(info.reject_reason != nullptr);

  // S16d: unsupported wire type is never half-parsed.
  const uint8_t group[] = {0x0B};
  info = tpms::decode_wheel_unit_info(group, sizeof(group));
  CHECK(!info.ok);
  CHECK(info.reject_reason != nullptr);
  return true;
}
