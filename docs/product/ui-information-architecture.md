# Cardputer UI — information architecture and layout specification

**Status: implemented (TPMS-003), host-tested and compile-verified; the
display and keyboard are PHYSICALLY UNVERIFIED — no live frame has ever
been shown on a display in this project, and no live voltage claim is
made.** The UI gate context (ADR-002) is unchanged; this IA exists on top
of the delivered passive scanner. Previews rendered from the same draw-op
lists live in [`docs/preview/`](../preview/index.html) (all values
simulated and labelled).

Screen: 240×135 ST7789, landscape. Design goal: glanceable tyre state at
arm's length outdoors, large legible type, and no number that the data
does not support. Tyre battery voltage is the primary value (the brief's
primary outcome); pressure and temperature are secondary.

## Journey IA (five screens)

```
DISCOVER ──enter──▶ ASSIGN ──enter,enter──▶ COMPARE ◀──esc── WHEEL
   ▲                                                (page keys: c, x)
   └──────────────── c/x page between discover · compare · diag ──▶ DIAG
```

### DISCOVER — stable browsable list over the bounded registry

Up to three visible rows in stable first-sighting order (never
signal-sorted), with an N MORE count when the registry holds more and
cursor scrolling across the whole list. Each row is two lines: a 2x
primary line — pseudonym (S0..S31, a stable registry index), state word
(FRESH/STALE/MISSING) and, when bound, the wheel word — plus a size-1
meta line with signal bars + dBm and the two ages; the strongest nearby
sensor carries a `*`
marker (signal is presentation, never identity). A wheel word appears
ONLY on a row the operator explicitly bound (an operator-made fact);
an unbound row never shows one. Enter on an unbound row opens ASSIGN;
enter on a bound row opens the BIG focused sensor view. Empty state
says so in words. The registry holds up to 32 sensors separate from the
four wheel bindings; bindings persist by identity (address AND address
type) across reboots.

### ASSIGN — explicit wheel identity

"ASSIGN S1 to which wheel?" with a top-down car glyph (FRONT labelled at
top), four wheel boxes labelled FL/FR/RL/RR, the cursor highlighted, and
the candidate's signal repeated as a bar with the words *not identity*.
Enter stages (a banner names wheel + slot + `enter=confirm esc=cancel`);
a second enter confirms and lands on COMPARE at that wheel; esc cancels;
`u` undoes after the fact. Confirming onto an occupied wheel evicts the
prior binding.

### WHEEL — focused reading

Wheel word + full name (or pseudonym + *unassigned*), state word, a
state-coloured strip, then tyre battery voltage LARGE (size 3), pressure
and temperature (size 2), **measured X ago** and **packet Y ago** as
separate labelled lines, signal with *hint not identity*, and the
verified activity counters.

### COMPARE — four wheels, car orientation

Quadrants titled FL/FR (top row, FRONT cue) and RL/RR. Bound wheels:
state word + 3px state strip, voltage large (size 2), pressure/temp,
ages. **Unassigned wheels are empty outlines with the word unassigned —
a candidate sensor never borrows a wheel position.** Cursor frame;
enter opens WHEEL for a bound wheel.

### DIAG — honest status

Session state, `radio step: NOT IMPLEMENTED`, `result: unavailable by
design`, keyboard-driver word (`driver unverified`). Read-only.

## Shared rules (all screens)

- **Words plus colours, never colour alone:** FRESH green, STALE amber,
  MISSING light grey; selection is inversion.
- **Unavailable is a word**, always smaller than a value could be, never
  a zero or a bare dash.
- **Two ages, two labels:** measurement age and packet (heard) age are
  separate values (`meas`/`pkt`), driven by the core's
  `last_measurement` retention (a sleep frame after a measurement never
  erases the values).
- **Signal is a hint, never identity:** monotonic bars + dBm + the word
  hint; candidates in slot order; no code path assigns by RSSI.
- **Controls always visible:** every screen's footer names its keys as
  `key=action` words; `u` (undo) works everywhere.
- **Bounds:** every draw op of every screen fits 240×135 (host test D11,
  mutation M8).
- **Low flicker:** the device diff-repaints only changed ops; no
  animation is required to read any state.

## Type scale

| Role | Size | Pixels |
|---|---|---|
| Primary value (WHEEL voltage) | 3 | 18×24 px/char |
| Secondary (pressure/temp, COMPARE value) | 2 | 12×16 |
| Headers, state words, meta, controls | 1 | 6×8 |

## Battery separation

Tyre-sensor battery (volts, from decoded millivolts) and Cardputer
battery are never co-plotted and never share a glyph. No percentage, no
remaining-life, no unsupported low-voltage threshold (brief).

## Controls

Primary: the Cardputer keyboard (opt-in UI build, official M5Cardputer
SDK — TCA8418 reader on Cardputer-Adv, GPIO matrix on the original;
compile-verified only). Arrows are cursor-only; `c`/`x` page;
enter selects/stages/confirms; esc cancels/returns; `u` undoes. Keys are
edge-debounced (a held enter cannot stage-and-confirm). Secondary: the
USB serial console drives the same host-tested controller (`help` lists
commands).

## Non-goals carried into the UI

- No wheel-position inference from RSSI or rotation (manual assignment
  only, with confirm and one-level undo).
- No trends, history, min/max/median until SD storage ships.
- No percentage or remaining-life for tyre batteries; no low-voltage
  alarm threshold.
- No radio diagnostic step: DIAG tells the truth (fail-closed).
