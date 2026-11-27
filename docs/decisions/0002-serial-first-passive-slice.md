---
axis: product
---

# ADR-0002 — Serial-first passive slice; UI gated on verified live voltage

Date: 2026-11-27 · Status: accepted · Knowledge entry: `ADR-002`

## Context

The brief makes tyre battery voltage the primary outcome, forbids fabricated
values, and gates UI investment on a verified measurement path. No awake real
frame exists anywhere in the evidence base: the only real capture is a
three-byte sleep frame, and upstream research reports never seeing an awake
advertisement from fitted sensors. Two decode paths exist — the passive
advertisement (hypothesis) and the GATT diagnostic `TPWheelUnitInfo` (typed
millivolt field, but it needs an active connection that is forbidden without
owner approval, and its VCSEC framing is unknown).

## Decision

1. Build the smallest slice that turns replayed or captured bytes into an
   honest, attributable serial line: strict frame validation, decode with
   default and legacy profiles, sleep/malformed rejection, heard-vs-measured
   state, activity counters, and a host replay CLI. Pure C++ core, no BLE or
   Arduino dependency, host-tested.
2. Passive *scan mode* is the only transport (no scan requests transmitted),
   enforced by a static no-connect fitness function.
3. `TPWheelUnitInfo` is decoded only from synthetic gist-schema bytes, as
   deferred evidence; the live path needs approval and unknown framing.
4. The UI is designed (`docs/product/ui-information-architecture.md`) but not
   implemented. Gate pass rule: at least 3 awake frames from the owner's own
   sensor, decoded millivolts within 1500–4300, stable within ±50 mV across
   those frames, seen on at least 3 of 4 distinct sensors. No reference-reading
   clause is claimed (a sealed sensor has no independent voltmeter) and wheel
   positions are not yet assignable.

## Consequences

- The slice is fully verifiable on the host without hardware claims.
- If awake advertisements never occur, the serial path still delivers
  sleep/activity truth, and the UI decision is revisited against the
  owner-approved diagnostic path.
- Deliberately not built: display UI, SD/CSV history, battery percentage,
  wheel assignment, GATT.

## Revisit triggers

- An approved live capture or diagnostic read produces real voltage evidence.
- Repeated awake frames are observed, or wheel assignment is agreed.
