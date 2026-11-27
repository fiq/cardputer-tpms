---
axis: product
---

# Architecture

```
core/            pure C++17: decode, slot state, serial reporter, diagnostic
                 round-trip. No Arduino, no BLE, no wall clock, no heap in
                 decode paths. Host-testable; the single source of truth.
firmware/        NimBLE-Arduino passive scan adapter for the ESP32-S3
                 (Cardputer). Serial output only. Forwarding TUs compile
                 core/src in place — the core is never copied.
apps/tpms_replay host CLI: capture JSONL -> serial lines (the demonstration).
tools/           Python: passive BlueZ capture (lescan --passive + btmon),
                 pseudonymising export.
tests/           host acceptance suite mapped to spec scenarios S1-S20;
                 differential vectors vs the pinned MIT reference decoder.
```

Rules:

- The dependency direction is strictly inward: `firmware/`, `apps/` and
  `tools/` may call `core/`; `core/` calls nothing outside itself.
- `core/` never depends on Arduino, NimBLE, BlueZ or any transport.
- Every time is injected (`received_ms`, `now_ms`); no wall clock in core.
- The decode is strict: unknown, truncated or implausible frames produce an
  outcome and no numeric fields — never a guess.
- Fitness functions enforce the boundary deterministically:
  `check-passive-only` rejects connection/client constructs under `core/`,
  `firmware/`, `apps/`, `tools/` and positively requires `setActiveScan(false)`
  in the firmware; `fixture-labelling` rejects unlabelled fixtures.

Deferred (approval-gated): the GATT diagnostic path. `TPWheelUnitInfo`
decoding exists for synthetic bytes only; VCSEC framing, signing and session
state are recorded unknowns, and no code path connects to a sensor.
