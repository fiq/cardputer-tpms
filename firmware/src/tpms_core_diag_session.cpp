// Forwarding translation unit: keeps core/ the single source of truth in the
// firmware build (the LDF route never linked an unreferenced library's own
// sources; see docs/runbooks/firmware-build.md).
#include "../../core/src/diag_session.cpp"
