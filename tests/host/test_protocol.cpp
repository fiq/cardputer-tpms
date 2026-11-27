// Acceptance tests S1-S8 and S20 for the frozen protocol.h contract.
#include <cstring>
#include <vector>

#include "fixtures.h"
#include "harness.h"
#include "tpms/protocol.h"

using tpms_fixture::advertisement;
using tpms_fixture::decode_payload;
using tpms_fixture::nominal_awake_payload;
using tpms_fixture::real_sleep_payload;

TEST_CASE("host/protocol_extract_tesla_payload", protocol_extract_tesla_payload) {
  // S1: complete advertisement 02 01 06 | 06 ff 2b 02 01 fe 03.
  const std::vector<uint8_t> adv = {0x02, 0x01, 0x06, 0x06, 0xFF,
                                    0x2B, 0x02, 0x01, 0xFE, 0x03};
  tpms::Frame frame{};
  CHECK(tpms::extract_tesla_payload(adv.data(), adv.size(),
                                    tpms::Source::advertisement, -62, 12345,
                                    &frame));
  CHECK(frame.length == 3);
  CHECK(frame.bytes[0] == 0x01);
  CHECK(frame.bytes[1] == 0xFE);
  CHECK(frame.bytes[2] == 0x03);
  CHECK(frame.source == tpms::Source::advertisement);
  CHECK(frame.rssi_dbm == -62);
  CHECK(frame.received_ms == 12345);
  return true;
}

TEST_CASE("host/protocol_reject_non_tesla_and_truncated",
          protocol_reject_non_tesla_and_truncated) {
  // S2: no 0x022B manufacturer element.
  const std::vector<uint8_t> other_company = {0x02, 0x01, 0x06, 0x05, 0xFF,
                                              0x34, 0x12, 0xAA, 0xBB};
  tpms::Frame frame{};
  CHECK(!tpms::extract_tesla_payload(other_company.data(), other_company.size(),
                                     tpms::Source::advertisement, 0, 0, &frame));
  CHECK(frame.length == 0);

  // S2: truncated mid-element (declared length runs past the buffer).
  const std::vector<uint8_t> truncated = {0x02, 0x01, 0x06, 0x06, 0xFF, 0x2B, 0x02};
  CHECK(!tpms::extract_tesla_payload(truncated.data(), truncated.size(),
                                     tpms::Source::advertisement, 0, 0, &frame));

  // S2: zero-length AD structure is malformed.
  const std::vector<uint8_t> malformed = {0x02, 0x01, 0x06, 0x00, 0xFF};
  CHECK(!tpms::extract_tesla_payload(malformed.data(), malformed.size(),
                                     tpms::Source::advertisement, 0, 0, &frame));

  // S2: nothing is decoded from a non-Tesla advertisement.
  const tpms::Reading reading = tpms::decode_advertisement(
      other_company.data(), other_company.size(), tpms::kDefaultProfile,
      tpms::Source::advertisement, 0, 0);
  CHECK(reading.outcome == tpms::Outcome::not_tesla);
  CHECK(!reading.has_pressure);
  CHECK(!reading.has_temperature);
  CHECK(!reading.has_battery);
  return true;
}

TEST_CASE("host/protocol_rejects_non_tpms_tesla_frame",
          protocol_rejects_non_tpms_tesla_frame) {
  // S20: a long 0x022B advertisement (vehicle/key shape) is not a sensor.
  std::vector<uint8_t> long_vehicle(20, 0x00);
  long_vehicle[0] = 0x01;
  long_vehicle[1] = 0x02;
  long_vehicle[2] = 0x0A;  // "awake" status
  long_vehicle[6] = 0x00;  // battery field decodes as 0 mV
  long_vehicle[7] = 0x00;
  CHECK(!tpms::looks_like_tpms(long_vehicle.data(), long_vehicle.size()));
  tpms::Reading reading = decode_payload(long_vehicle);
  CHECK(reading.outcome == tpms::Outcome::not_a_sensor);
  CHECK(!reading.has_pressure);
  CHECK(!reading.has_temperature);
  CHECK(!reading.has_battery);

  // S20: an over-long sleep-status frame is not the short sleep record either.
  long_vehicle[2] = 0x03;
  CHECK(!tpms::looks_like_tpms(long_vehicle.data(), long_vehicle.size()));
  reading = decode_payload(long_vehicle);
  CHECK(reading.outcome == tpms::Outcome::not_a_sensor);

  // S20: an awake frame whose battery is not a plausible cell voltage.
  // 0x05DB = 1499 mV: one millivolt below the documented 1500 floor.
  const std::vector<uint8_t> implausible_battery = {0x01, 0x02, 0x0A, 0x86,
                                                    0x01, 0x48, 0xDB, 0x05};
  CHECK(!tpms::looks_like_tpms(implausible_battery.data(),
                               implausible_battery.size()));
  reading = decode_payload(implausible_battery);
  CHECK(reading.outcome == tpms::Outcome::not_a_sensor);
  CHECK(!reading.has_battery);
  CHECK(!reading.has_pressure);

  // Boundary: the documented floor itself (1500 mV) is plausible.
  const std::vector<uint8_t> boundary_battery = {0x01, 0x02, 0x0A, 0x86,
                                                 0x01, 0x48, 0xDC, 0x05};
  CHECK(tpms::looks_like_tpms(boundary_battery.data(),
                              boundary_battery.size()));
  reading = decode_payload(boundary_battery);
  CHECK(reading.outcome == tpms::Outcome::ok);
  CHECK(reading.has_battery);
  CHECK_NEAR(reading.battery_volts, 1.500, 0.0005);
  return true;
}

TEST_CASE("host/decode_nominal_reference_vector",
          decode_nominal_reference_vector) {
  // S3: synthetic 390 / 72 / 3050 vector.
  const tpms::Reading reading = decode_payload(nominal_awake_payload());
  CHECK(reading.outcome == tpms::Outcome::ok);
  CHECK(reading.awake);
  CHECK(reading.has_pressure);
  CHECK(reading.has_temperature);
  CHECK(reading.has_battery);
  CHECK_NEAR(reading.pressure_bar, 2.900, 0.0005);
  CHECK_NEAR(reading.temperature_c, 22.0, 0.05);
  CHECK_NEAR(reading.battery_volts, 3.050, 0.0005);
  CHECK(reading.raw_pressure == 390);
  CHECK(reading.raw_temperature == 72);
  CHECK(reading.raw_battery_mv == 3050);
  CHECK(reading.status == 0x0A);
  CHECK(std::strcmp(reading.frame.source == tpms::Source::advertisement
                        ? "advertisement"
                        : "other",
                    "advertisement") == 0);
  CHECK(reading.frame.received_ms == 1000);
  CHECK(std::strcmp(tpms::kDefaultProfile.name, "default") == 0);
  return true;
}

TEST_CASE("host/decode_legacy_profile_matches_published_fit",
          decode_legacy_profile_matches_published_fit) {
  // S4: legacy ESP32 fit: psi = (raw-100)/7, degF = raw-1.
  const std::vector<uint8_t> payload = nominal_awake_payload();
  const tpms::Reading reading =
      tpms::decode(payload.data(), payload.size(), tpms::kLegacyProfile);
  CHECK(reading.outcome == tpms::Outcome::ok);
  const double expected_bar = (390.0 - 100.0) / (7.0 * 14.5037737730);
  CHECK_NEAR(reading.pressure_bar, expected_bar, 0.001);
  CHECK_NEAR(reading.pressure_bar * 14.5037737730, 290.0 / 7.0, 0.01);
  const double expected_c = ((72.0 - 1.0) - 32.0) * 5.0 / 9.0;
  CHECK_NEAR(reading.temperature_c, expected_c, 0.05);
  CHECK_NEAR(reading.temperature_c, 21.7, 0.05);
  CHECK_NEAR(reading.battery_volts, 3.050, 0.0005);
  CHECK(std::strcmp(tpms::kLegacyProfile.name, "legacy") == 0);
  return true;
}

TEST_CASE("host/decode_real_sleep_frame_publishes_nothing",
          decode_real_sleep_frame_publishes_nothing) {
  // S5: the one real captured frame: manufacturer payload 01 fe 03.
  const tpms::Reading reading = decode_payload(real_sleep_payload());
  CHECK(reading.outcome == tpms::Outcome::asleep);
  CHECK(!reading.awake);
  CHECK(!reading.has_pressure);
  CHECK(!reading.has_temperature);
  CHECK(!reading.has_battery);
  CHECK(reading.status == 0x03);
  CHECK(reading.raw_byte0 == 0x01);
  CHECK(reading.raw_byte1 == 0xFE);
  CHECK(reading.frame.length == 3);
  return true;
}

TEST_CASE("host/decode_sleep_with_residual_bytes_is_not_a_measurement",
          decode_sleep_with_residual_bytes) {
  // S6: sleep status with leftover pressure/temperature bytes.
  const std::vector<uint8_t> residual = {0x01, 0x02, 0x03, 0x86,
                                         0x01, 0x48, 0xEA, 0x0B};
  tpms::Reading reading = decode_payload(residual);
  CHECK(reading.outcome == tpms::Outcome::asleep);
  CHECK(!reading.has_pressure);
  CHECK(!reading.has_temperature);
  CHECK(reading.raw_pressure == 390);       // preserved diagnostics only
  CHECK(reading.raw_temperature == 72);
  CHECK(reading.has_battery);               // present and plausible
  CHECK_NEAR(reading.battery_volts, 3.050, 0.0005);

  // A residual battery outside the plausible window is not claimed either.
  const std::vector<uint8_t> zero_battery = {0x01, 0x02, 0x03, 0x86,
                                             0x01, 0x48, 0x00, 0x00};
  reading = decode_payload(zero_battery);
  CHECK(reading.outcome == tpms::Outcome::asleep);
  CHECK(!reading.has_battery);
  CHECK_NEAR(reading.battery_volts, 0.0, 0.0005);
  return true;
}

TEST_CASE("host/decode_rejects_short_awake_frame",
          decode_rejects_short_awake_frame) {
  // S7: awake status with fewer than the eight measurement bytes.
  const std::vector<uint8_t> seven = {0x01, 0x02, 0x0A, 0x86, 0x01, 0x48, 0xEA};
  tpms::Reading reading = decode_payload(seven);
  CHECK(reading.outcome == tpms::Outcome::too_short);
  CHECK(!reading.has_pressure);
  CHECK(!reading.has_temperature);
  CHECK(!reading.has_battery);

  const std::vector<uint8_t> two = {0x01, 0x02};
  reading = decode_payload(two);
  CHECK(reading.outcome == tpms::Outcome::too_short);
  CHECK(!reading.has_pressure);
  return true;
}

TEST_CASE("host/decode_rejects_implausible_pressure",
          decode_rejects_implausible_pressure) {
  // S8: raw 0 -> -1.0 bar; raw 2000 -> 19.0 bar. Reject the whole reading.
  const std::vector<uint8_t> too_low = {0x01, 0x02, 0x0A, 0x00,
                                        0x00, 0x48, 0xEA, 0x0B};
  tpms::Reading reading = decode_payload(too_low);
  CHECK(reading.outcome == tpms::Outcome::implausible);
  CHECK(!reading.has_pressure);
  CHECK(!reading.has_temperature);
  CHECK(!reading.has_battery);
  CHECK(reading.raw_pressure == 0);  // diagnostics survive a rejection

  const std::vector<uint8_t> too_high = {0x01, 0x02, 0x0A, 0xD0,
                                         0x07, 0x48, 0xEA, 0x0B};
  reading = decode_payload(too_high);
  CHECK(reading.outcome == tpms::Outcome::implausible);
  CHECK(!reading.has_pressure);
  CHECK(!reading.has_battery);

  // Boundary: raw 1100 -> 10.0 bar is still plausible.
  const std::vector<uint8_t> ceiling = {0x01, 0x02, 0x0A, 0x4C,
                                        0x04, 0x48, 0xEA, 0x0B};
  reading = decode_payload(ceiling);
  CHECK(reading.outcome == tpms::Outcome::ok);
  CHECK_NEAR(reading.pressure_bar, 10.0, 0.0005);
  return true;
}
