# TPMS-004 — independent verification evidence (software only)

Date: 2026-11-28. Branch: `task/tpms-004-registry-persistence`.
Verifier: supervisor, independently on the final tree.
Evidence logs: `/tmp/tpms-004-independent` (session-local).

## Result: PASS (software verification only)

| Gate | Command | Result |
|---|---|---|
| Static analysis | `.agentic-template/bin/project lint` | OK |
| Host + tool tests | `.agentic-template/bin/project test` | OK (107 host cases + tool tests) |
| Contract/state checks | `.agentic-template/bin/project check` | all validators OK |
| Readiness | `.agentic-template/bin/project ready` | PASS |
| Mutation testing | `python3 tools/mutate.py` | 16/16 mutants killed |
| Firmware (default) | `pio run -e cardputer` | SUCCESS |
| Firmware (UI) | `pio run -e cardputer-ui` | SUCCESS |
| Firmware (DIAG) | `pio run -e cardputer-diag` | SUCCESS |

Firmware runs used `PLATFORMIO_CORE_DIR=/tmp/opencode/pio-core`.

## Scope and limits (honest labels)

- Delivered **SOFTWARE ONLY**. Nothing was flashed; no hardware, live
  scan, GATT session, enrolment, configuration or diagnostic
  transmission was performed.
- Firmware persistence (NVS assignments blob, LittleFS sightings
  snapshot), the keyboard driver and the display remain
  **physically unverified**. Physical validation is pending and
  owner-gated; the manual checklist is in
  `specs/changes/TPMS-004-registry-persistence/design.md` section 7.
- Measured `gSightings` .bss (145.5 KB) is recorded in design.md
  section 8 for the owner gate; re-measure free heap before flashing.
- Diagnostics remain unavailable by design; NEW_SENSOR_INFO (35=2) and
  WHEEL_ROTATION_DIRECTION (35=3) are unencodable. Live use requires a
  proven offline protocol implementation AND explicit owner approval.
