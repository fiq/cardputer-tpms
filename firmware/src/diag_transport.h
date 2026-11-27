// Manual diagnostic GATT transport — TPMS-002, compile-gated.
//
// Evidence labels (keep truthful — nothing here may claim a working path):
//   PROTOCOL-DEFINED: the TPDataRequest payload (typed encoder in the core)
//     and the TPWheelUnitInfo reply schema (gist 9407e8d0). Characteristic
//     short ids 0212/0213 appear in the pinned upstream report, but their
//     full 128-bit UUIDs, the VCSEC envelope, signing and session framing
//     are UNKNOWN — none of them is invented or implemented here.
//   IMPLEMENTED: the session lifecycle below (tick enforcement, operator
//     enable/disable, bounded bookkeeping) and the transport's radio seam.
//   NOT IMPLEMENTED (recorded, not a silent TODO): the radio step itself.
//     No connection is ever attempted: perform_request is a stub that always
//     fails closed. A real attempt requires, first, an operator-selected
//     target sensor and verified characteristic UUIDs, plus a bounded,
//     asynchronous connect/indicate/cleanup flow with tests. Until then the
//     only honest behaviour is "no radio traffic".
//   SYNTHETIC-TESTED: the session logic is host-tested; the transport seam
//     has no behaviour to test beyond failing closed.
//   PHYSICALLY UNVERIFIED: no sensor has ever been contacted by this code.
//
// Safety contract: this module compiles only behind -DTPMS_ENABLE_DIAG=1
// (opt-in env cardputer-diag); even there it transmits nothing until the
// operator enables a session on the serial console, and after that it still
// performs no connection — the stub fails closed. It never writes to,
// configures or enrols a sensor.
#pragma once

#if TPMS_ENABLE_DIAG

#include <cstdint>

#include "tpms/diag_session.h"

namespace tpms {

// Attach the session whose lifecycle this transport enforces. The session is
// disabled until the operator explicitly enables it (serial console).
void diag_transport_begin(DiagSession* session);

// Called from loop(): enforces the session's tick(). The radio step is the
// recorded not-implemented seam above: begin_request() arms the session, and
// the request bytes are made available for inspection, but no connection is
// attempted and no indication is awaited.
void diag_transport_tick(uint32_t now_ms);

// True when a request is armed and its bytes are available but the radio
// step has not been implemented. The serial reporter uses this to say so
// instead of implying progress.
bool diag_request_armed_not_transmitted();

}  // namespace tpms

#endif  // TPMS_ENABLE_DIAG
