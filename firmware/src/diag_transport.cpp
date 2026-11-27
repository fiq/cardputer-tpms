// Manual diagnostic GATT transport — implementation (compile-gated).
// See diag_transport.h: the radio step is NOT implemented and always fails
// closed. No NimBLE client is created, no connection is attempted, nothing
// is transmitted. This is a deliberate, recorded seam — not a silent TODO.
#if TPMS_ENABLE_DIAG

#include "diag_transport.h"

namespace tpms {
namespace {

DiagSession* gSession = nullptr;

}  // namespace

void diag_transport_begin(DiagSession* session) { gSession = session; }

void diag_transport_tick(uint32_t now_ms) {
  if (gSession == nullptr) {
    return;
  }
  // Session bounds (timeouts, request budget, expiry-requires-re-enable)
  // are enforced here every pass; the radio step below never runs.
  gSession->tick(now_ms);
  if (gSession->state() == DiagState::awaiting_reply) {
    // NOT IMPLEMENTED (recorded seam): a real run needs an operator-selected
    // target, verified characteristic UUIDs and a bounded asynchronous
    // connect/indicate/cleanup flow with tests. Until then the request
    // simply times out inside the session — bounded, transmitted nothing.
    // The serial reporter states "diag=request armed, not transmitted".
  }
}

bool diag_request_armed_not_transmitted() {
  return gSession != nullptr &&
         gSession->state() == DiagState::awaiting_reply;
}

}  // namespace tpms

#endif  // TPMS_ENABLE_DIAG
