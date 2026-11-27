# TPMS-003 — UX journey: explicit wheel identity, keyboard-first controls

Owner-directed scope (2026-11-27/28): review the firmware UI/dashboard UX and
implement a coherent practical UX on top of the delivered passive scanner,
without touching the passive-only guarantees or the diagnostic approval
gate. The MicroPython sibling app was reviewed read-only for ideas; this
implementation aims to exceed it in honesty and usability.

## Why

The v1 quadrant grid placed candidate sensors inside wheel-titled
quadrants ("FL S0"), implying a wheel association the operator never made,
and mixed discovery, assignment and comparison into one screen. The brief
demands: explicit manually assigned wheel positions, no RSSI-inferred
certainty, measurement age separate from packet age, honest
stale/unavailable states, voltage as a primary outcome, and a safe
stationary workflow. Nothing may fabricate values or imply a verified
reading where none exists.

## What changed

- Core: `WheelAssignment` (stage/confirm/cancel/undo, one wheel per slot),
  `UiController` (journey state machine: discover → assign → wheel →
  compare → diag) + `KeyEdges` (rising-edge key debouncer), display
  composers for the five screens with signal bars, car glyph, state words
  + colours, both ages, and the unavailable word.
- Core honesty fix: `Status.last_measurement` added — a sleep frame after
  an awake frame no longer erases the measured values (reporter and UI
  render from the last measurement; heard state from the last frame).
- Firmware: Cardputer keyboard via the official M5Cardputer SDK
  (TCA8418 on Cardputer-Adv, GPIO matrix on the original), edge-debounced
  through the host-tested `KeyEdges`; serial console keeps identical
  semantics through the same controller; display executor diff-repaints
  DrawOps (low flicker); dashboard JSON gains wheel, ages, RSSI, pending
  assignment and an accessible word+colour page.
- Layout bounds test (D11) with mutation M8 guards against clipped
  footers/overlaps; mutations M1–M6 guard identity, staging and ages.

## Evidence labels

- Host-tested: assignment semantics (W), controller journeys and
  accidental inputs (K), key edges (KE), layout and honesty (D),
  measurement retention; mutation-proven (MUTATION_LOG.md).
- Compile-verified only: keyboard adapter, display executor, dashboard —
  PHYSICALLY UNVERIFIED, not ready; the DIAG screen and serial log state
  this honestly.
- Not implemented by design: any radio diagnostic step (fail-closed).

## Non-goals

On-device assignment persistence, trends/history, battery percentage,
keyboard driver changes upstream, any active GATT, flashing, push of
main.
