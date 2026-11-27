# ADR-003 — Journey IA: explicit wheel identity, keyboard-first controls

Date: 2026-11-27
Status: proposed (implemented compile-verified; physically unverified)
Relates to: ADR-002, CON-001, DOM-001

## Context

TPMS-002 delivered gated display/dashboard surfaces with a quadrant grid
whose unbound quadrants showed candidate sensors under wheel titles
("FL S0"). Review found that layout implies a wheel association the
operator never made, and mixed discovery, assignment and comparison into
one screen. The owner asked for a coherent practical UX: explicit wheel
positions, manual assignment with confirm and undo, no RSSI-inferred
certainty, separated ages, honest unavailable states, and keyboard-first
controls on the device (serial console secondary).

## Decision

1. **Journey IA** (five screens): DISCOVER candidates (no wheel words at
   all) → ASSIGN via a car glyph with explicit FL/FR/RL/RR words and
   two-enter staging → WHEEL focused voltage view → COMPARE car grid
   where unassigned wheels are empty outlines that never show a
   candidate sensor → DIAG honest status. One host-tested
   `UiController` state machine drives both the keyboard and the serial
   console, so the two surfaces cannot drift.
2. **Signal is a hint, never identity.** Candidates are listed in stable
   slot order; signal is drawn as monotonic bars + dBm + the word "hint"
   (+ "not identity" on the assign/detail screens). No code path sorts
   or assigns by RSSI.
3. **Keyboard-first via the official M5Cardputer SDK** (MIT): the SDK's
   `Keyboard_Class::begin()` selects the TCA8418 I2C reader on
   Cardputer-Adv (the Mesh Kit's keyboard) and the GPIO-matrix reader on
   the original Cardputer, from M5 board detection. A pure core
   `KeyEdges` debouncer (host-tested) makes held keys single-fire, so a
   held enter cannot stage-and-confirm in one hold. The keyboard is
   **compile-verified only**: board detection on the generic devkitc-1
   build target is an open unknown and the DIAG screen says so; no
   readiness claim is made.
4. **Voltage primary** (the brief's primary outcome) at the largest type
   size; pressure and temperature secondary; every state is a word plus
   a colour (never colour alone); measurement age and packet age are
   separate labelled values; unavailable is a word, never a zero.
5. Layout invariants are enforced by a host bounds test (D11): every
   draw op of every screen in every realistic state must fit 240x135.

## Consequences

- The false wheel-identity association is closed at the layout level and
  guarded by mutation M3 (a v1-regression mutation fails the suite).
- Candidate slots are bounded with operator-controlled recovery, NOT
  starvation-free: four fresh unbound neighbors can still hold all four
  slots until the operator stages and confirms a slot release (the `r`
  key on DISCOVER or the console `release <slot>` command; a wheel-bound
  slot is never releaseable and never displaced; mutation M10). Sensors
  heard while the table is full are counted as untracked FRAMES (per
  rejected frame, not unique sensors). The fully automatic
  any-neighbor-cannot-block-me property is deliberately NOT claimed.
- The passive scan uses the installed NimBLE 1.4.x asynchronous overload
  `start(duration, scanCompleteCB, is_continue)` — the loop never blocks
  on a scan burst, so keyboard, console and dashboard stay responsive.
  The BLE callback only decodes and enqueues into a bounded ring; all
  slot/controller/serial mutation happens on the loop task. Cross-task
  shared state is synchronized: the ring and its drop counter live under
  a portMUX (reads via a mux-guarded helper), and `gScanComplete` is a
  volatile flag set by the scan-completion callback and consumed on the
  loop task. The callback never blocks and never touches hardware
  connections.
- Wheel assignments are RAM/session-only: a reboot clears them. No
  persistence exists and none is claimed.
- The default passive env is unchanged (no display/keyboard deps); the
  keyboard and display compile only in `cardputer-ui`/`cardputer-diag`.
- Undo is one level (the last confirmed change); a deeper history would
  need a different data structure with no evidence of need.
- Revisit when: the board revision is confirmed and the keyboard is
  physically validated; the owner wants on-device assignment
  persistence; or more than four concurrent candidates must be tracked
  automatically (a larger bounded table would need its own spec).

## Validation

- Host: K1–K12 controller cases, KE1 key-edge case, D1–D11 layout cases;
  mutations M1–M8 recorded in `tests/host/MUTATION_LOG.md`.
- Firmware: all three PlatformIO envs compile (default passive-only,
  cardputer-ui, cardputer-diag); `check-passive-only` green.
- Previews: `docs/preview/index.html` renders the same DrawOp lists.
