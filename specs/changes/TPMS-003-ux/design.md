# TPMS-003 UX redesign — design plan (v2, journey IA)

Status: planned (implementation starts after the independent review below).
Scope owner: lead agent. Reviewer: NeuralWatt Flex subagent (foreground).

## 1. Problem with the current v1 IA

The quadrant grid puts *candidate sensors inside wheel-titled quadrants*
("FL S0"). Even with the word "unassigned", the position implies an
association between a candidate and a wheel the operator never made. The
journey also mixed assignment, comparison and discovery into one screen,
raising cognitive load. The first mockup page reflected that IA and was
judged underwhelming.

## 2. Screen IA (five screens + one global banner)

```
DISCOVER ──enter──▶ ASSIGN ──enter,enter──▶ COMPARE ◀──esc── WHEEL
   ▲                                                  │
   └────────── page keys: discover · compare · diag ──┴──▶ DIAG
```

1. **DISCOVER** — candidate sensors only. No wheel words appear on this
   screen at all. Rows: pseudonym (S0..), state word, signal bars + dBm +
   the word "hint", ages line. Selected row inverted. Empty state words:
   "no sensors yet · passive scan only".
2. **ASSIGN** — "which wheel is S<n>?" Top-down car glyph with four wheel
   boxes labelled FL/FR/RL/RR (front at top). Arrows move the wheel cursor
   (no wrap). Enter stages (global banner), second enter confirms and
   auto-navigates to COMPARE on that wheel; esc cancels back to DISCOVER.
   The candidate's signal is repeated as a bar with "not identity" words.
3. **WHEEL** — focused single wheel: voltage primary (size 3, the brief's
   primary outcome), pressure/temperature size 2, both ages labelled,
   signal hint + counters. Up/down cycles wheels; esc returns.
4. **COMPARE** — car-oriented grid, front row on top. Unassigned wheels
   render as an *empty outline + the word unassigned* and never a sensor
   pseudonym. Assigned wheels show voltage (size 2), state word, ages.
   Enter opens WHEEL for the cursor wheel.
5. **DIAG** — honest status screen: session state words, "radio step NOT
   IMPLEMENTED", read-only. No screen here implies a live diagnostic.

Global: while a binding is staged, an inverted banner appears on every
screen naming wheel + slot + "enter=confirm esc=cancel". `u` (undo) works
in every mode. Unknown keys map to `UiKey::none` and change nothing.

## 3. UX states (host-testable controller)

- Modes: `discover | assign | wheel | compare | diag`.
- State: discover selection (slot), assign wheel cursor, compare wheel
  cursor, wheel slot, plus the owned `WheelAssignment` (staged/undo).
- Edge rules: enter in ASSIGN requires two presses (stage, then confirm);
  esc cancels a staged change *before* exiting; no key auto-repeat (the
  firmware keyboard adapter edge-detects; the controller itself is pure).
- The serial console drives the same controller methods (parity by
  construction, K10).

## 4. Interaction map

| Mode | keys | action |
|---|---|---|
| discover | up/down | select candidate (clamped to seen sensors) |
| | enter | open ASSIGN for the selected candidate |
| | right/left | page to COMPARE / DIAG |
| assign | arrows | move wheel cursor (car layout, no wrap) |
| | enter | stage, then confirm (second press) |
| | esc | cancel staged, else return to DISCOVER |
| compare | arrows | move wheel cursor |
| | enter | open WHEEL for that wheel's slot |
| | left/right | page to DISCOVER / DIAG |
| wheel | up/down | cycle wheels |
| | esc | return to COMPARE |
| diag | esc | return to COMPARE |
| any | u | undo the last confirmed change |

## 5. Accessibility and outdoor use

- Every state is a word plus a colour (FRESH green, STALE amber, MISSING
  grey); colour is never the only signal; selection is inversion (works
  without colour vision).
- Minimum meta type size 1 (6×8 px); primary value size 3 on WHEEL, size 2
  on COMPARE; unavailable words are always small so they cannot pose as
  numbers; backlight at 255.
- Signal is always bar + dBm + the word "hint"; ages always labelled
  ("meas"/"pkt"); no animation is required to read any state; repaint is
  diff-based (low flicker), no blinking.

## 6. Device constraints and keyboard driver facts (verified upstream)

- 240×135 ST7789; M5GFX built-in font 6×8 px per char at size 1; bounded
  DrawOp lists (≤96 ops), no heap in composers, no PSRAM.
- Keyboard: official `m5stack/M5Cardputer` SDK (MIT). Its
  `Keyboard_Class::begin()` selects **TCA8418KeyboardReader** when
  `M5.getBoard() == board_M5CardputerADV` and **IOMatrixKeyboardReader**
  for the original Cardputer, so both revisions are covered by the SDK.
  `KeysState` exposes level booleans (`up/down/left/right/enter/esc`) plus
  printable chars; arrows also arrive as `;` `,` `.` `/` (silkscreen) and
  the fn layer. The firmware adapter adds **edge detection** so a held key
  cannot auto-repeat (a held enter must not stage-and-confirm in one hold).
- The keyboard is compile-verified only in this environment: **no hardware
  validation claim**; all surfaces carry "keyboard unverified on hardware"
  labelling and the feature is not called ready.
- Default PlatformIO env stays passive-only (no keyboard/display deps);
  `cardputer-ui` and `cardputer-diag` opt-in envs add the M5 deps.

## 7. Acceptance criteria (exact)

Existing W1–W9 (wheels model) and the state-retention tests stay green
unchanged. New/rewritten:

- **K1** boot → discover, nothing selected beyond S0, no pending.
- **K2** discover up/down clamps to seen sensors; enter opens ASSIGN with
  the selected candidate.
- **K3** ASSIGN arrows move the wheel cursor in car order, no wrap.
- **K4** enter stages (banner state, nothing committed); second enter
  confirms and navigates to COMPARE with that wheel selected.
- **K5** esc with a staged change cancels it and stays; esc without a
  staged change returns to DISCOVER.
- **K6** `u` reverts the last confirmed change from any mode.
- **K7** COMPARE enter opens WHEEL for the cursor wheel's slot; up/down
  cycles; esc returns to COMPARE.
- **K8** page keys move discover ↔ compare ↔ diag.
- **K9** accidental/unknown keys change nothing; the single-binding
  invariant holds after a chaotic sequence.
- **K10** console parity: the same semantics through console entry points.
- **K11** `quadrant_slot` remains deterministic slot order (never signal).
- **D1** DISCOVER shows candidates with pseudonym + state word + signal
  bar ops; no FL/FR/RL/RR word appears on the DISCOVER screen.
- **D2** COMPARE quadrants are titled by wheel position with a FRONT
  orientation cue; an unassigned quadrant contains the word unassigned
  and *no* sensor pseudonym.
- **D3** state words present with pairwise-distinct colours.
- **D4** unavailable fields render the word, never a number.
- **D5** WHEEL: voltage at size 3; pressure/temp size 2; both ages
  labelled; signal + "not identity".
- **D6** staged banner on every screen: wheel + slot + confirm/cancel.
- **D7** signal bars are ≥3 monotonic-height rects beside the dBm number
  and the word hint.
- **D8** every screen's footer names its controls as key=action words.
- **D9** measurement age and packet age are separate labelled values.
- **D10** DIAG screen states unavailability and NOT IMPLEMENTED honestly.

## 8. Testing strategy (including mutation tests)

- Host acceptance suite: rewritten `test_ui_controller.cpp` (K1–K11) and
  `test_display.cpp` (D1–D10); the rest of the suite must stay green
  untouched. Tests are written first and observed red via stubs, then
  implemented; every mutation below is observed red then restored, and
  recorded in `tests/host/MUTATION_LOG.md`:
  - **M1** `undo()` returns without restoring → K6 (+ W5/W7/W8) red.
  - **M2** ASSIGN enter confirms without staging → K4 red (no banner).
  - **M3** COMPARE fills an unassigned quadrant with a candidate sensor
    (the v1 regression) → D2 red.
  - **M4** state word suppressed → D3 red.
  - **M5** ages collapsed to one unlabeled number → D9 red.
  - **M6** signal bars lose monotonic height → D7 red.
  - **M7** (firmware-only) keyboard edge detection removed — not
    host-provable; documented as a compile/review check with the
    limitation stated in the handoff.
- Preview parity: `apps/tpms_preview` renders the same composers;
  `tools/render_previews.py` performs structural asserts (scene count,
  required words, no leaked template artifacts) when generating the page.
- Firmware: compile-only for keyboard/display; default env unchanged and
  `check-passive-only` must stay green (no new gates, no connect tokens).

## 9. ADR / docs / handoff updates

- New ADR-003: journey IA, false-identity elimination, keyboard-first via
  the official SDK, serial secondary, voltage primary; recorded in
  `docs/decisions/0003-*.md` and `.agents/knowledge/decisions/`.
- `docs/product/ui-information-architecture.md` rewritten to this IA with
  an honest implementation status.
- `docs/preview/` regenerated from the new DrawOps; README updated.
- `specs/changes/TPMS-003-ux/` gets proposal.md + change.toon with the
  W/K/D scenario set and acceptance map.
- `HANDOFF.toon` updated with evidence, risks and the not-ready labelling.

## 10. Dependency order

1. this plan → 2. independent Flex review (recorded below) → 3. address
findings → 4. core composers + D tests → 5. controller + K tests →
6. mutations M1–M6 → 7. preview tool + page regeneration → 8. firmware
keyboard adapter + wiring + PIO deps → 9. full build matrix (host, lint,
check, passive-only, PIO default/ui/diag) → 10. docs/ADR/spec/handoff →
11. independent implementation review + fixes → final verify and push.

## 11. Independent review record (NeuralWatt Flex, foreground)

Reviewed 2026-11-27T21:47Z, verdict **APPROVE-WITH-FINDINGS**. Findings and
dispositions (all addressed in the implemented design):

| # | Severity | Finding | Resolution |
|---|---|---|---|
| 1 | blocker | COMPARE binds arrows to both cursor motion and paging | Arrows are cursor-only in every mode; paging uses dedicated keys `c` (COMPARE) and `x` (DIAG) available in every mode; K8 covers |
| 2 | major | re-assignment onto an occupied wheel unspecified | Confirming onto an occupied wheel evicts the prior binding (explicit, one wheel per slot); new K12 |
| 3 | major | enter on an unassigned wheel in COMPARE unspecified | Defined no-op (the cursor already reads unassigned); K7 asserts |
| 4 | major | two-enter confirm guarded only by firmware edge detection | Edge detection extracted as a pure core unit (`KeyEdges`), host-tested: a held enter across polls emits exactly one edge; M7 becomes host-provable |
| 5 | major | SDK `begin()` board detection may not select TCA8418 on the generic devkitc-1 target | DIAG screen shows a keyboard-present word (D10); firmware prints an honest serial warning when `M5.getBoard()` is not a Cardputer board; detection stays an recorded unknown until hardware |
| 6 | major | DISCOVER row order unspecified (RSSI sorting would read as identity) | Rows are stable slot order (S0..), never signal-sorted; D1 asserts the order matches slot order |
| 7 | minor | candidate list unbounded | The existing firmware cap (four slots, `kMaxSlots`) already bounds candidates; cited here, no new mechanism |
| 8 | minor | grey MISSING and size-1 words marginal in sunlight | `kColorMissing` lightened (0xBDF7); words remain the primary signal; documented tradeoff |
| 9 | minor | esc asymmetry and diagram/table mismatch | Fixed return paths documented: WHEEL→COMPARE, COMPARE/DIAG→DISCOVER; diagram arrows corrected to the c/x paging model |
| 10 | note | enter on an empty DISCOVER unspecified | Defined no-op; K1/K2 cover |

