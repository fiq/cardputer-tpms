// Host acceptance tests for the bounded manual diagnostic session
// (TPMS-002; request allowlist tightened by TPMS-004: only
// pressure_temperature is encodable or stageable — new_sensor_info is
// the enrolment-key request and is refused everywhere).
// Every byte on the wire in these tests is synthetic; no sensor is contacted.
#include "harness.h"

#include <cstddef>
#include <cstdint>

#include "tpms/diag_session.h"

namespace {

using tpms::DiagRequest;
using tpms::DiagSession;
using tpms::DiagSessionConfig;
using tpms::DiagState;
using tpms::WheelUnitInfo;

// Arrange helper: a session with deterministic short bounds.
DiagSession make_session(uint32_t session_ms = 30000, uint32_t reply_ms = 5000,
                         uint8_t max_requests = 4) {
  DiagSessionConfig config;
  config.session_timeout_ms = session_ms;
  config.reply_timeout_ms = reply_ms;
  config.max_requests = max_requests;
  return DiagSession(config);
}

}  // namespace

TEST_CASE("host/diag_session_disabled_by_default", diag_disabled_default) {
  DiagSession session = make_session();
  CHECK(!session.enabled());
  CHECK(session.state() == DiagState::disabled);
  // Even the one allowlisted request is refused while disabled.
  CHECK(!session.begin_request(DiagRequest::pressure_temperature, 100));
  CHECK(session.request_bytes() == nullptr);
  CHECK(session.request_bytes_len() == 0);
  return true;
}

TEST_CASE("host/diag_session_requires_explicit_enable", diag_explicit_enable) {
  DiagSession session = make_session();
  CHECK(!session.begin_request(DiagRequest::pressure_temperature, 10));
  session.enable(20);
  CHECK(session.enabled());
  CHECK(session.state() == DiagState::idle);
  CHECK(session.begin_request(DiagRequest::pressure_temperature, 25));
  CHECK(session.request_bytes_len() == 3);
  CHECK(session.state() == DiagState::awaiting_reply);
  return true;
}

TEST_CASE("host/diag_request_encodes_field35_varint", diag_request_encoding) {
  uint8_t buf[8] = {};
  // Field 35, wire type 0 -> key varint 0x118 -> bytes 0x98 0x02; the one
  // allowlisted value is pressure_temperature (35=1).
  CHECK(tpms::encode_tpdata_request(DiagRequest::pressure_temperature, buf,
                                    sizeof(buf)) == 3);
  CHECK(buf[0] == 0x98);
  CHECK(buf[1] == 0x02);
  CHECK(buf[2] == 0x01);
  // Allowlist (TPMS-004): forbidden requests encode to nothing at all.
  CHECK(tpms::encode_tpdata_request(DiagRequest::none, buf, sizeof(buf)) == 0);
  CHECK(tpms::encode_tpdata_request(DiagRequest::new_sensor_info, buf,
                                    sizeof(buf)) == 0);
  CHECK(tpms::encode_tpdata_request(DiagRequest::wheel_rotation_direction,
                                    buf, sizeof(buf)) == 0);
  // Too small a buffer also yields no bytes.
  CHECK(tpms::encode_tpdata_request(DiagRequest::pressure_temperature, buf,
                                    2) == 0);
  return true;
}

TEST_CASE("host/diag_forbidden_requests_are_refused_end_to_end",
          diag_forbidden_refused) {
  // DG1/A7: new_sensor_info (enrolment key) and wheel_rotation_direction
  // are refused at the encoder AND at begin_request, even with the
  // session enabled — and never leave request bytes behind.
  DiagSession session = make_session();
  session.enable(0);
  CHECK(session.enabled());
  uint8_t buf[8] = {};

  CHECK(tpms::encode_tpdata_request(DiagRequest::new_sensor_info, buf,
                                    sizeof(buf)) == 0);
  CHECK(!session.begin_request(DiagRequest::new_sensor_info, 10));
  CHECK(session.request_bytes() == nullptr);
  CHECK(session.request_bytes_len() == 0);
  CHECK(session.outstanding_request() == DiagRequest::none);

  CHECK(tpms::encode_tpdata_request(DiagRequest::wheel_rotation_direction,
                                    buf, sizeof(buf)) == 0);
  CHECK(!session.begin_request(DiagRequest::wheel_rotation_direction, 20));
  CHECK(session.request_bytes() == nullptr);
  CHECK(session.request_bytes_len() == 0);
  CHECK(session.outstanding_request() == DiagRequest::none);

  // The refusals never poison the session: the allowlisted read still works.
  CHECK(session.state() == DiagState::idle);
  CHECK(session.begin_request(DiagRequest::pressure_temperature, 30));
  CHECK(session.request_bytes_len() == 3);
  return true;
}

TEST_CASE("host/diag_allowlist_predicate", diag_allowlist) {
  // DG2: one predicate decides the allowlist — true only for
  // pressure_temperature.
  CHECK(tpms::diag_request_allowed(DiagRequest::pressure_temperature));
  CHECK(!tpms::diag_request_allowed(DiagRequest::none));
  CHECK(!tpms::diag_request_allowed(DiagRequest::new_sensor_info));
  CHECK(!tpms::diag_request_allowed(DiagRequest::wheel_rotation_direction));
  return true;
}

TEST_CASE("host/diag_session_reply_roundtrip_completes", diag_reply_roundtrip) {
  DiagSession session = make_session();
  session.enable(0);
  CHECK(session.begin_request(DiagRequest::pressure_temperature, 5));
  // Synthetic TPWheelUnitInfo: battery 3011 mV (the Synacktiv slide value),
  // TI CRC one byte, MLX CRC two bytes.
  const uint8_t reply[] = {0x0A, 0x01, 0xAB, 0x12, 0x02, 0xCD, 0xEF, 0x18, 0xC3, 0x17};
  const WheelUnitInfo* info = session.on_reply(reply, sizeof(reply), 20);
  CHECK(info != nullptr);
  CHECK(info->ok);
  CHECK(info->has_battery);
  CHECK(info->battery_mv == 3011);
  CHECK(info->has_ti_crc);
  CHECK(info->ti_crc_len == 1);
  CHECK(info->has_mlx_crc);
  CHECK(info->mlx_crc_len == 2);
  CHECK(session.state() == DiagState::done);
  CHECK(session.requests_used() == 1);
  CHECK(session.replies_ok() == 1);
  CHECK(session.request_bytes() == nullptr);  // no request outstanding now
  return true;
}

TEST_CASE("host/diag_session_reply_timeout_expires_and_blocks", diag_reply_timeout) {
  DiagSession session = make_session(30000, 5000, 4);
  session.enable(1000);
  CHECK(session.begin_request(DiagRequest::pressure_temperature, 2000));
  CHECK(session.tick(2000 + 4999) == DiagState::awaiting_reply);
  CHECK(session.tick(2000 + 5000) == DiagState::expired);
  CHECK(session.request_bytes() == nullptr);  // cleanup happened
  CHECK(!session.begin_request(DiagRequest::pressure_temperature, 7100));
  // Operator must re-enable: the bounded mode never self-recovers.
  CHECK(session.state() == DiagState::expired);
  session.disable();
  session.enable(7200);
  CHECK(session.begin_request(DiagRequest::pressure_temperature, 7300));
  CHECK(session.state() == DiagState::awaiting_reply);
  return true;
}

TEST_CASE("host/diag_session_request_budget_is_bounded", diag_request_budget) {
  DiagSession session = make_session(60000, 1000, 2);
  session.enable(0);
  const uint8_t reply[] = {0x18, 0xCD, 0x19};  // battery 3277 mV only
  for (int i = 0; i < 2; ++i) {
    CHECK(session.begin_request(DiagRequest::pressure_temperature,
                                static_cast<uint32_t>(i * 100)));
    const WheelUnitInfo* info =
        session.on_reply(reply, sizeof(reply), static_cast<uint32_t>(i * 100 + 50));
    CHECK(info != nullptr);
    CHECK(info->ok);
    CHECK(info->battery_mv == 3277);
  }
  CHECK(!session.begin_request(DiagRequest::pressure_temperature, 300));
  CHECK(session.state() == DiagState::exhausted);
  CHECK(session.requests_used() == 2);
  return true;
}

TEST_CASE("host/diag_malformed_reply_does_not_complete_request", diag_bad_reply) {
  DiagSession session = make_session();
  session.enable(0);
  CHECK(session.begin_request(DiagRequest::pressure_temperature, 0));
  // Truncated varint: the reply is malformed, so the request must keep
  // awaiting until the reply timeout governs it.
  const uint8_t bad[] = {0x98};
  const WheelUnitInfo* info = session.on_reply(bad, sizeof(bad), 10);
  CHECK(info != nullptr);
  CHECK(!info->ok);
  CHECK(session.state() == DiagState::awaiting_reply);
  CHECK(session.replies_ok() == 0);
  // And expiry then cleans up.
  CHECK(session.tick(5000) == DiagState::expired);
  CHECK(session.request_bytes() == nullptr);
  return true;
}

TEST_CASE("host/diag_reply_after_expiry_is_never_completed", diag_late_reply) {
  DiagSession session = make_session();
  session.enable(0);
  CHECK(session.begin_request(DiagRequest::pressure_temperature, 0));
  CHECK(session.tick(30000) == DiagState::expired);
  const uint8_t reply[] = {0x18, 0xD3, 0x17};
  const WheelUnitInfo* info = session.on_reply(reply, sizeof(reply), 31000);
  // The decode still happens (it is pure), but no request is completed and
  // the session stays expired until the operator re-enables.
  CHECK(info != nullptr);
  CHECK(session.state() == DiagState::expired);
  CHECK(session.replies_ok() == 0);
  return true;
}

TEST_CASE("host/diag_disable_cancels_outstanding", diag_disable_cleans) {
  DiagSession session = make_session();
  session.enable(0);
  CHECK(session.begin_request(DiagRequest::pressure_temperature, 0));
  session.disable();
  CHECK(!session.enabled());
  CHECK(session.state() == DiagState::disabled);
  CHECK(session.request_bytes() == nullptr);
  CHECK(session.request_bytes_len() == 0);
  CHECK(session.outstanding_request() == DiagRequest::none);
  return true;
}

TEST_CASE("host/diag_forbidden_values_refused", diag_forbidden_values) {
  // DG1/DG2/A7: exactly one request value is allowed; NEW_SENSOR_INFO
  // (enrolment public-key reply) and WHEEL_ROTATION_DIRECTION never
  // produce bytes anywhere.
  uint8_t buf[8] = {};
  CHECK(tpms::diag_request_allowed(DiagRequest::pressure_temperature));
  CHECK(!tpms::diag_request_allowed(DiagRequest::none));
  CHECK(!tpms::diag_request_allowed(DiagRequest::new_sensor_info));
  CHECK(!tpms::diag_request_allowed(DiagRequest::wheel_rotation_direction));
  CHECK(tpms::encode_tpdata_request(DiagRequest::new_sensor_info, buf,
                                    sizeof(buf)) == 0);
  CHECK(tpms::encode_tpdata_request(DiagRequest::wheel_rotation_direction, buf,
                                    sizeof(buf)) == 0);
  DiagSession session = make_session();
  session.enable(0);
  CHECK(!session.begin_request(DiagRequest::new_sensor_info, 10));
  CHECK(session.request_bytes() == nullptr);
  CHECK(session.request_bytes_len() == 0);
  CHECK(!session.begin_request(DiagRequest::wheel_rotation_direction, 20));
  CHECK(session.request_bytes() == nullptr);
  // The allowlisted read still works with the same session.
  CHECK(session.begin_request(DiagRequest::pressure_temperature, 30));
  CHECK(session.request_bytes_len() == 3);
  return true;
}
