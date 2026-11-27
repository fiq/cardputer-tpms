# TPMS-002 — bounded manual diagnostics and gated UI surfaces (minimal proposal)

Owner-directed scope (2026-11-27): skip MicroPython; reuse the delivered
C++/NimBLE core. Add bounded manual diagnostics of individual sensors, typed
Protobuf decode, and the smallest useful Cardputer UI and web dashboard,
without touching the delivered passive scanner.

## Why
The passive path cannot prove voltage by itself (awake frames never observed
in evidence), so a bounded, explicitly-enabled, read-only diagnostic path was
requested — implemented fail-closed — plus evidence surfaces for voltage and
the verified activity counters.

## What exists now (evidence labels)
- protocol-defined: TPDataRequest field 35; TPWheelUnitInfo fields 1/2/3
  (pinned gist revision); 16-bit characteristics 0212/0213 recorded upstream.
- implemented + synthetic-tested: DiagSession bounds and typed request
  encoder (9 host cases, mutation-proven timeout).
- implemented + compile-verified only: dashboard (credential-gated, refuses
  an open AP), display (large voltage type, "unavailable" never sized as a
  number), fail-closed diag transport (no connection attempted).
- physically verified: nothing (no sensor, no hardware, no live GATT, no
  flash in this run).

## Constraints carried
No connection attempt exists in code; enabling a session is a serial-console
operator action; the radio step needs an operator-selected target, verified
UUIDs and bounded async connect before it may exist. No live GATT, write,
configure, enrol, flash or push.
