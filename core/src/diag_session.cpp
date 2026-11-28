// Bounded manual diagnostic session — implementation of diag_session.h.
// See the header for the four evidence labels and the safety contract.
#include "tpms/diag_session.h"

namespace tpms {
namespace {

// Field 35, wire type 0 -> key varint (35 << 3) = 280 = 0x118 -> 0x98 0x02.
constexpr uint8_t kTagTpDataRequest[2] = {0x98, 0x02};

}  // namespace

bool diag_request_allowed(DiagRequest request) {
  return request == DiagRequest::pressure_temperature;
}

size_t encode_tpdata_request(DiagRequest request, uint8_t* out, size_t cap) {
  // FAIL CLOSED: only the allowlisted read produces bytes. A forbidden
  // request yields no bytes at all — there is no path that stages or
  // transmits NEW_SENSOR_INFO or WHEEL_ROTATION_DIRECTION.
  if (out == nullptr || !diag_request_allowed(request) || cap < 3) {
    return 0;
  }
  out[0] = kTagTpDataRequest[0];
  out[1] = kTagTpDataRequest[1];
  out[2] = static_cast<uint8_t>(request);
  return 3;
}

DiagSession::DiagSession(const DiagSessionConfig& config)
    : config_(config),
      state_(DiagState::disabled),
      enabled_(false),
      request_outstanding_(false),
      session_started_ms_(0),
      request_started_ms_(0),
      requests_used_(0),
      replies_ok_(0),
      request_len_(0),
      request_bytes_{},
      last_reply_{} {}

void DiagSession::enable(uint32_t now_ms) {
  enabled_ = true;
  state_ = DiagState::idle;
  session_started_ms_ = now_ms;
  cleanup_outstanding();
}

void DiagSession::disable() {
  enabled_ = false;
  state_ = DiagState::disabled;
  cleanup_outstanding();
}

bool DiagSession::enabled() const { return enabled_; }

DiagState DiagSession::state() const { return state_; }

void DiagSession::cleanup_outstanding() {
  request_outstanding_ = false;
  request_len_ = 0;
  request_bytes_[0] = 0;
}

bool DiagSession::begin_request(DiagRequest request, uint32_t now_ms) {
  if (!enabled_ || !diag_request_allowed(request)) {
    return false;  // forbidden requests never stage, even when enabled
  }
  if (state_ != DiagState::idle && state_ != DiagState::done) {
    return false;  // disabled, awaiting, expired or exhausted
  }
  if (request_outstanding_) {
    return false;  // one outstanding request, never pipelined
  }
  if (requests_used_ >= config_.max_requests) {
    state_ = DiagState::exhausted;
    return false;
  }
  const size_t len = encode_tpdata_request(request, request_bytes_,
                                           sizeof(request_bytes_));
  if (len == 0) {
    return false;
  }
  request_len_ = len;
  request_outstanding_ = true;
  request_started_ms_ = now_ms;
  ++requests_used_;
  state_ = DiagState::awaiting_reply;
  return true;
}

const uint8_t* DiagSession::request_bytes() const {
  return request_outstanding_ ? request_bytes_ : nullptr;
}

size_t DiagSession::request_bytes_len() const {
  return request_outstanding_ ? request_len_ : 0;
}

DiagRequest DiagSession::outstanding_request() const {
  if (!request_outstanding_ || request_len_ < 3) {
    return DiagRequest::none;
  }
  return static_cast<DiagRequest>(request_bytes_[2]);
}

const WheelUnitInfo* DiagSession::on_reply(const uint8_t* bytes, size_t len,
                                           uint32_t now_ms) {
  if (bytes == nullptr || len == 0) {
    return nullptr;
  }
  last_reply_ = decode_wheel_unit_info(bytes, len);
  (void)now_ms;  // reply validity is governed by tick(), not arrival time
  if (!last_reply_.ok) {
    return &last_reply_;  // malformed: request stays awaiting its timeout
  }
  if (!request_outstanding_) {
    return &last_reply_;  // unsolicited: decoded, never completes a request
  }
  request_outstanding_ = false;
  request_len_ = 0;
  ++replies_ok_;
  state_ = DiagState::done;
  return &last_reply_;
}

DiagState DiagSession::tick(uint32_t now_ms) {
  if (!enabled_) {
    return state_;
  }
  const uint32_t session_elapsed = now_ms - session_started_ms_;
  if (session_elapsed >= config_.session_timeout_ms) {
    cleanup_outstanding();
    state_ = DiagState::expired;
    return state_;
  }
  if (request_outstanding_) {
    const uint32_t request_elapsed = now_ms - request_started_ms_;
    if (request_elapsed >= config_.reply_timeout_ms) {
      cleanup_outstanding();  // bounded: no retry, no unbounded wait
      state_ = DiagState::expired;
    }
  }
  return state_;
}

uint32_t DiagSession::requests_used() const { return requests_used_; }

uint32_t DiagSession::replies_ok() const { return replies_ok_; }

}  // namespace tpms
