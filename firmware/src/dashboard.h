// Web dashboard — TPMS-002, compile-gated.
//
// IMPLEMENTED. Compile status is recorded in HANDOFF.toon (the opt-in env
// must actually build for a compile claim; nothing here is physically
// verified). It renders the same verified counters and availability flags the
// serial reporter emits: voltage only when a frame carried it ("unavailable"
// otherwise, never zero), plus the passive-scan activity counters.
//
// Disabled in the default build: -DTPMS_ENABLE_DASHBOARD=1 opts in. The
// dashboard is read-only and device-local; it exposes no control of the
// diagnostic session beyond status (enabling a session is a physical
// operator action, not a web action).
#pragma once

#if TPMS_ENABLE_DASHBOARD

#include <Arduino.h>

#include <cstdint>

namespace tpms {

// Begin serving on the given AP/STA credentials (call from setup()).
void dashboard_begin(const char* ssid, const char* password);

// One-pass server handle(); call from loop().
void dashboard_tick();

// Device-local, read-only JSON status; DEFINED IN main.cpp (external
// linkage) because the slot state lives there. Declared here so the
// dashboard TU and main.cpp agree on one external symbol.
String dashboard_status_json();

}  // namespace tpms

#endif  // TPMS_ENABLE_DASHBOARD
