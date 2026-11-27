# Plan — TPMS-001 (dependency ordered)

Session start 2026-11-27T12:53Z (confirmed by `date -u` at 13:58Z:
2026-11-27T13:58:19Z — the reviewer's environment showing 11-28 is a local
timezone artifact; all times here are UTC). Shared absolute deadline
**2026-11-27T14:48:54Z**. Final 15 minutes (from 14:33Z) are reserved for
regression and handoff. **Only the user may authorise an extension**; no
reviewer can grant budget, and none is assumed. Work stops and workers are
cancelled at 14:33Z regardless.

## Constraints that shape the plan (hard gates)

| Gate | Rule | Enforcement |
|---|---|---|
| Passive only | No GATT connection, request, write, bond or enrolment. Diagnostic decode is reachable only from replayed synthetic bytes. | static fitness function + tests (below) |
| Passive *scanning* | Active BLE scanning transmits scan requests to the sensor; that is an active probe. Scanning must be passive mode. | NimBLE `setActiveScan(false)` (or passive scan params); BlueZ/bleak `scanning_mode="passive"`; asserted by S13/S17 |
| No flash | Firmware is cross-compiled and sized only. USB flash needs explicit approval. | nothing in the tree invokes esptool/flash targets |
| No push | Local commits on `task/tpms-v1` only. No remote creation. | lead-only git operations |
| No global config | No NixOS or system-level changes; dev shell lives in `flake.nix`. | review |
| No sensor identity in fixtures | Addresses/names replaced by sequential pseudonyms on export; unsalted hashes forbidden (a 48-bit MAC is brute-forceable); only labelled synthetic fixtures are committed; real captures stay local and uncommitted. | S14 |
| Three strikes | Stop repeating an identical repair after three attempts; record evidence and next hypothesis. | lead |
| UI gate | No UI implementation until a live sensor voltage measurement path is verified. Pass rule: ≥3 awake frames from the owner's own sensor, decoded mV within 1500–4300, stable within ±50 mV across those frames, seen on at least 3 of 4 distinct sensors. (No independent voltmeter reference exists for a sealed in-wheel sensor, so no reference-reading clause is claimed; wheel *positions* are not yet assignable — the gate counts distinct sensors.) Until then UI is design-only. | gate definition recorded here and in `PROJECT_PROFILE.toon` |
| Budget authority | An extra hour is authorised by the user only. A Claude Opus review is a precondition the user may require, never a grant. | plan text |

## Static fitness functions (wired into `project check`)

1. `passive-only`: reject any occurrence of `NimBLEClient`, `BLEClient`,
   `createClient`, `->connect(`, `.Connect(`, `BleakClient`, `bluetoothctl scan on`
   in `firmware/`, `apps/`, `core/` and `tools/`. New call sites need an explicit
   allowlist entry with a reason.
2. `no-fabricated-constants`: reject committed fixture files under
   `tests/fixtures/` that are not labelled synthetic in the first record or file
   header.

## Team shape (bounded, not persistent)

One accountable lead. Fan-out is to bounded subagents in isolated worktrees,
each with a disjoint file set, a hard report-by time and no shared mutable state
— not a persistent team. The user has explicitly authorised bounded workers.
Sequential role passes remain the fallback if a worker cannot be dispatched or
returns unusable work; any lost independent challenge is recorded in
`HANDOFF.toon.team_fallback`.

## Evidence base and its limits

Nothing in this plan is a verified measurement path. What exists is
upstream-documented decode rules and one real captured sleep frame; the rest is
synthetic. Each claim below keeps fact separate from inference.

| Source | Pinned | Fact (observed) | Inference (hypothesis, unproven) |
|---|---|---|---|
| `anufryieu/tesla-tpms-ble` | `dd5cd70` (MIT) | one real captured sleep frame `01 fe 03`; field layout documented; no awake advertisement observed from the fitted units (2 advert events in 3 hours); GATT pressure path reported working upstream | advert carries voltage in bytes 6–7 as mV; pressure is absolute kPa; temperature is °C + 50 |
| `cunzulatu/Tesla_BLE_TPMS` | `4ac6018` (MIT) | original ESP32 fit `psi=(raw-100)/7`, `°F=raw-1`, flagged approximate | the fit generalises |
| Synacktiv Hexacon 2024 deck, slide 14 | fetched 2026-11-27, `docs/intake/` | a pretty-printed `TPWheelUnitInfo { TIAppCRC, MLXAppCRC, batteryVoltage_mV: 3011 }` is displayed as a standard reply | a real unit replies with a typed mV field (no bytes, framing or envelope shown) |
| `erwin314` VCSEC proto gist | `9407e8d037bec246aa148912febf573c6bff46cc`, 2022-04-02 | schema text pulled from Tesla Android app 4.4.4: `TPDataRequest_E` with `NEW_SENSOR_INFO = 2`; `TPWheelUnitInfo` fields `TIAppCRC=1`, `MLXAppCRC=2`, `batteryVoltage_mV=3` | the field numbers match this sensor's firmware; the reply is reachable without signing or encryption |

Consequences, stated plainly:

1. The `TPWheelUnitInfo` bytes used in tests are **synthetic**, encoded from
   the gist schema; the test is a schema round-trip, not a wire-capture proof.
2. Zero real awake frames exist in any source here. The `390/72/3050` awake
   vector is **synthetic**, built from the upstream-documented layout.
3. Advert voltage, and any voltage at all, is a hypothesis until a real
   capture from the owner's sensor exists. Physical acceptance is pending.
4. VCSEC framing, signing and session state around the diagnostic reply are
   unknown and recorded as an unknown in `PROJECT_PROFILE.toon`.
5. Board revision (Cardputer ADV vs Stamp-S3A) is unconfirmed against M5Stack
   documentation; no flash claim is made.

The evidence citations live as knowledge entry `CON-001`; facts, inferences,
URLs, revisions and access dates are recorded there.

## Work packages and dependency order

```
T1 frozen core API headers ──┬─> T2 decoder ──┬─> T5 host acceptance tests
      (lead)                 │                ├─> T6 replay CLI
                             │                └─> T3 state ──> T4 reporter
                             ├─> T9 TPWheelUnitInfo decoder + fixtures
                             └─> T10 activity counters
T5 + T4 ──> T8 capture tool (Python, passive) ──> integration
T1 ──> T7 firmware adapter (NimBLE passive) + cross-compile size
T7,T8 ──> T12 specialisation, CI, docs, handoff
T11 UI IA/layout spec (design only; blocked from implementation by the UI gate)
```

Parallel fan-out (up to three bounded workers, isolated worktrees):

| Worker | Owns | Depends on |
|---|---|---|
| W1 core | `core/`, `tests/host/`, `apps/tpms_replay/`, root `CMakeLists.txt` | T1 |
| W2 firmware | `firmware/`, `docs/runbooks/firmware-build.md` | T1 |
| W3 docs/state | `PROJECT_PROFILE.toon`, `CUSTOMIZE_THIS_PROJECT.toon`, `README.md`, `docs/wiki/product/*`, `docs/decisions/0002-*`, `docs/product/ui-information-architecture.md` | T1 (read only) |

Lead owns T1, T8, T12 command specialisation, `flake.nix`, `HANDOFF.toon`,
knowledge entries, integration, regression and independent verification.

## Acceptance criteria (software, testable now)

Mapped to `change.toon` scenarios S1–S19. A scenario is met only when its named
test exists, was observed failing before the implementation (or was proven to
fail by mutation), and passes on the integrated branch.

| ID | Criterion |
|---|---|
| S1–S2 | Manufacturer payload extracted verbatim for `0x022B`; non-Tesla/truncated ignored with a reason |
| S20 | Tesla company id with a non-TPMS shape (vehicle/key advert, implausible battery) rejected as not-a-sensor; company id alone is not identity |
| S3–S4 | synthetic 390/72/3050 vector → 290 kPa, 22.0 °C, 3.050 V; legacy profile reproduces `(raw-100)/7` psi and `(raw-1)` °F |
| S5–S6 | Real sleep frame `01 fe 03` publishes nothing; residual bytes after a sleep status are not a measurement |
| S7–S8 | Short awake frame and implausible pressure rejected wholesale with a reason |
| S9–S10 | Stale after the window with age; sleep-only slot is missing, never zero |
| S11–S12 | Serial line carries value, unit, source, age, freshness; `unavailable` when a field is absent |
| S13–S14 | Passive-mode capture writes raw+time+source, initiates no connection and transmits no scan request; export uses sequential pseudonyms, committed fixtures synthetic-only |
| S15–S17 | gist-schema `TPWheelUnitInfo` round-trip on synthetic bytes (3011 mV); truncated reply unavailable; default passive path never connects and never active-scans |
| S18–S19 | Sleep-only counters; awake-after-gap counters and awake window |

Additional non-scenario gates:

- A differential check of the C++ decoder against the pinned MIT reference
  decoder (`dd5cd70`) over a generated vector set, recorded with the decoder's
  SHA-256.
- `project lint`, `project test`, `project build`, `project check`, `project ready`
  green on the integrated branch.
- Firmware cross-compile attempted; if the toolchain cannot be obtained, record
  the exact failure and keep the target build documented and reproducible.
- Physical acceptance explicitly recorded as **pending**, with the reason.

## Verification of the plan itself

Reviewed before fan-out by an independent Claude Opus agent (verdict: *not
ready for fan-out*, seven gate findings). The corrections applied from that
review: synthetic labelling of the 3011 mV and awake vectors and re-titling the
diagnostic test as a schema round-trip; explicit recording of zero real awake
frames and of unknown VCSEC framing; gist revision pinned (`9407e8d0…`, access
date recorded) with gist field numbers marked as a hypothesis; the diagnostic
path demoted from "primary outcome" to deferred, approval-gated; passive
*scanning* mode made an explicit gate with a static no-connect fitness function;
the UI gate given a concrete pass rule; company id alone demoted from identity
(new scenario S20); unsalted hashes forbidden in favour of sequential pseudonyms;
the extra-hour clause corrected so only the user can authorise it; the fan-out
justified as bounded subagents rather than a persistent team; evidence citations
recorded in knowledge entry `CON-001` with URLs, revisions and access dates.

## Budget and stop rules

- 12:53–13:25 plan + independent review.
- 13:25–14:05 fan-out and build–verify–repair.
- 14:05–14:33 integration, regression, evidence.
- 14:33–14:48 handoff, final commit. No work past 14:48:54Z.
- Three identical failed repair attempts on the same fault ends that thread.
