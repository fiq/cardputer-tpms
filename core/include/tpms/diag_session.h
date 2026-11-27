// Bounded manual diagnostic session — TPMS-002.
//
// Evidence status of what lives here (keep these four labels truthful):
//   PROTOCOL-DEFINED: ToTPWheelUnitMessage.TPDataRequest is field 35 of the
//     message a car sends to a wheel unit, and TPWheelUnitInfo carries
//     TIAppCRC=1, MLXAppCRC=2, batteryVoltage_mV=3 (gist revision 9407e8d0,
//     CON-001). The request enum values come from TPDataRequest_E.
//   IMPLEMENTED: this state machine and the typed request encoder below.
//   SYNTHETIC-TESTED: the host suite drives every path with synthetic bytes.
//   PHYSICALLY UNVERIFIED: no sensor has ever been connected; the VCSEC
//     envelope, signing and session framing around these messages are UNKNOWN.
//
// Safety contract of the session (bounded manual diagnostic mode):
//   - disabled by default; enable() must be called by an explicit user action;
//   - at most one outstanding request, never retried automatically;
//   - the whole session and each request are bounded by injected-clock
//     timeouts enforced in tick(); expiry clears pending bytes and refuses
//     further traffic until the operator disables and re-enables;
//   - read-only by construction: nothing here writes to a sensor, configures
//     or enrols one. The only transmitted payload is the TPDataRequest query.
#pragma once

#include <cstddef>
#include <cstdint>

#include "tpms/diagnostic.h"

namespace tpms {

// TPDataRequest_E from the pinned gist excerpt (protocol-defined).
enum class DiagRequest : uint8_t {
  none = 0,
  pressure_temperature = 1,
  new_sensor_info = 2,
  wheel_rotation_direction = 3,
};

struct DiagSessionConfig {
  uint32_t session_timeout_ms = 30000;  // whole session, from enable()
  uint32_t reply_timeout_ms = 5000;     // per outstanding request
  uint8_t max_requests = 4;             // session lifetime cap
};

// Maximum encoded size of one TPDataRequest message (field 35 varint + value).
constexpr size_t kDiagRequestMaxBytes = 8;

enum class DiagState : uint8_t {
  disabled,        // no diagnostic traffic is possible
  idle,            // enabled, no outstanding request
  awaiting_reply,  // one request outstanding, inside its reply timeout
  done,            // a reply was decoded; more requests may remain in budget
  expired,         // a timeout fired; cleanup done; operator must re-enable
  exhausted,       // request budget spent; operator must re-enable
};

class DiagSession {
 public:
  explicit DiagSession(const DiagSessionConfig& config);

  // Explicit operator action; starts the session timeout window.
  void enable(uint32_t now_ms);
  // Operator action or cleanup path: cancels any outstanding request.
  void disable();
  bool enabled() const;
  DiagState state() const;

  // Start one typed request. Fails (returns false) when disabled, expired,
  // exhausted, a request is already outstanding or the budget is spent.
  // The encoded bytes live until the request completes, times out or the
  // session is disabled.
  bool begin_request(DiagRequest request, uint32_t now_ms);

  // Encoded TPDataRequest bytes for the outstanding request, or length 0.
  const uint8_t* request_bytes() const;
  size_t request_bytes_len() const;
  DiagRequest outstanding_request() const;

  // Decode a received reply. Always decodes into the scratch slot (returned
  // pointer, never null when len > 0); only a valid decode while a request is
  // outstanding completes it. A malformed reply leaves the request awaiting
  // its timeout: the transport may still be mid-delivery.
  const WheelUnitInfo* on_reply(const uint8_t* bytes, size_t len,
                                uint32_t now_ms);

  // Enforce both timeouts and return the resulting state. tick() is where
  // cleanup happens: expiry clears the outstanding request.
  DiagState tick(uint32_t now_ms);

  uint32_t requests_used() const;
  uint32_t replies_ok() const;

 private:
  void cleanup_outstanding();

  DiagSessionConfig config_;
  DiagState state_;
  bool enabled_;
  bool request_outstanding_;
  uint32_t session_started_ms_;
  uint32_t request_started_ms_;
  uint32_t requests_used_;
  uint32_t replies_ok_;
  size_t request_len_;
  uint8_t request_bytes_[kDiagRequestMaxBytes];
  WheelUnitInfo last_reply_;
};

// Typed protobuf encoding of ToTPWheelUnitMessage { TPDataRequest = request }
// (field 35, wire type 0; proto value per TPDataRequest_E). Returns the
// encoded length, or 0 when request is none or the buffer is too small.
size_t encode_tpdata_request(DiagRequest request, uint8_t* out, size_t cap);

}  // namespace tpms
