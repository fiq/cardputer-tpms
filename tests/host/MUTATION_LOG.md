# Mutation evidence (host suite)

Procedure per AGENTS.md: break what a test guards, watch it go red, restore,
rerun green. Recorded by the lead after finishing worker W1's incomplete slice.

| Mutation | Result |
|---|---|
| `kDefaultProfile.temperature_offset` 50.0 → 51.0 in `core/src/protocol.cpp` | 3 tests FAIL: `host/decode_nominal_reference_vector`, `host/report_fresh_line_carries_source_and_age`, `host/differential_reference_vectors` (the differential test caught the break against the pinned reference expectations) |
| restored | 18/18 PASS |

Also observed failing before implementation was complete (not mutation, real):

- `host/protocol_rejects_non_tpms_tesla_frame` failed on its first green run:
  the test vector `0x05DC` (1500 mV) is exactly the documented plausibility
  floor (`1500 <= mv <= 4300`, CON-001), so the implementation was right and
  the test was wrong. Fixed by moving the vector to 1499 mV and adding a
  boundary assertion that 1500 mV IS accepted — coverage was strengthened,
  not weakened.
- `tests/fixtures/replay_demo.jsonl` first used AD length 0x09 for an
  8-byte-payload manufacturer element (correct length 0x0B); the decoder
  correctly rejected the malformed stream as too short, producing empty
  replay output. The fixture was wrong, not the decoder.
- `apps/tpms_replay` hex parser initially rejected `adv_hex` containing
  spaces; fixed to skip whitespace (the capture format allows spaced hex).

Tests NOT independently mutation-proven this session (lead timebox): the
diagnostic round-trip and state-machine cases beyond the shared decode break
above; they are exercised through the same `decode`/`observe` paths that the
recorded mutation broke.

## Post-review re-verification (Opus re-review blocker #4)

S13, S14 and S17 changed after their tests were first written, so each was
mutation-proven after the fact:

| Mutation | Result |
|---|---|
| `--passive` removed from `build_scan_command()` (tools/tpms_capture.py) | FAIL `tools/capture_records_without_connecting`; restored → PASS |
| `pseudonymise()` keeps addresses instead of popping them | FAIL `tools/capture_export_redacts_identifiers` ([pseudonyms] subcheck); restored → PASS |
| `gScan->setActiveScan(false);` call removed from firmware/src/main.cpp | FAIL `host/passive_adapter_never_connects` (positive check); restored → PASS |

The first S17 mutation attempt exposed a checker weakness: the positive check
matched a *comment* mentioning `setActiveScan(false)` rather than the call.
The check was tightened to the call form `->setActiveScan(false)` and the
mutation re-run to prove it now fails. Additionally, removing the address
`rec.pop` in `export` alone did NOT fail S14 — that path receives
already-pseudonymised input, so the meaningful redaction mutation is in
`pseudonymise()`; recorded here rather than hidden.

## Supervisor-directed hardening (post-delivery)

The comment weakness was closed completely: the positive check now walks
lines and requires the needle on a line that is not a `//`, `*` or `;`
comment. Proof by mutation, both directions:

| Mutation | Result |
|---|---|
| call replaced by `// gScan->setActiveScan(false); call commented out` (comment contains the exact call text) | FAIL `host/passive_adapter_never_connects` (non-comment requirement); restored → PASS |
| no mutation (real call present) | PASS |

A repo-wide sweep for voltage overclaims found none: every "verified
voltage" match is a gate definition, a requirement, or the owner's own
brief/kickoff text. No document claims a sensor voltage was measured.

## TPMS-003 UX core (wheels, display composer, measurement retention)

New surfaces were written test-first: 19 new host cases (10 wheels, 8
display, 1 state retention) were observed red where possible and then
proven to fail under mutation after implementation:

| Mutation | Result |
|---|---|
| `WheelAssignment::undo()` reports failure without restoring the mapping | FAIL `host/wheels_undo_restores_previous_mapping`, `host/wheels_displaced_wheel_freed_on_confirm`, `host/wheels_clear_all_is_staged_and_undoable`; restored → PASS |
| `last_awake_ = reading;` removed from `SensorSlot::observe` (a sleep frame after a measurement erases the measured values) | FAIL `host/report_sleep_after_measurement_keeps_values`, `host/report_fresh_line_carries_source_and_age`, `host/display_detail_shows_large_reading_and_all_fields`; restored → PASS |
| grid state word suppressed (`word = ""`, colour without a word) | FAIL `host/display_grid_bound_wheel_shows_state_word_and_colour`; restored → PASS |

The second mutation found a real product gap, not just test weakness: the
frozen `Status.last` is the last retained frame (which may be sleep), so
measured values disappeared from the reporter and any future UI once a
sleep frame followed an awake frame. `Status.last_measurement` was added
additively (state.h) and the reporter now renders values from it; the new
state test pins the behaviour at the core boundary.

## TPMS-003 journey IA v2 (mutations M2-M6)

All five were observed red under mutation, then restored and re-run green
(the earlier M1 undo mutation section above still covers undo):

| Mutation | Result |
|---|---|
| M2: ASSIGN enter confirms immediately without a second press | FAIL `host/ui_two_enters_stage_then_confirm`, `host/ui_esc_cancels_staged_or_returns`, `host/ui_undo_reverts_from_any_mode`, `host/ui_compare_enter_and_wheel_view`; restored → PASS |
| M3: COMPARE fills an unassigned quadrant with a candidate pseudonym (the v1 false-association regression) | FAIL `host/display_compare_titles_and_never_shows_candidates`; restored → PASS |
| M4: DISCOVER state word suppressed (colour without a word) | FAIL `host/display_discover_lists_candidates_without_wheel_words`, `host/display_state_words_have_distinct_colours`; restored → PASS |
| M5: discover ages collapsed to unlabelled numbers | FAIL `host/display_ages_separate_labels`; restored → PASS |
| M6: signal bars lose monotonic height | FAIL `host/display_signal_bars_monotonic`; restored → PASS |

## Supervisor blocker fixes (displacement, async scan) — mutation M9

| Mutation | Result |
|---|---|
| M9: displacement bound-guard made semantically dead (`assigned_count() == 99`) | FAIL `host/wheels_displacement_never_evicts_bound`; restored → PASS. (Note: fully deleting the guard is also caught, but by -Wunused-parameter at compile level; the dead-guard form proves the TEST fails, not just the compiler.) |

The two other supervisor blockers were verified by build + review rather
than host mutation: the asynchronous scan start overload
(`start(duration, scanCompleteCB, is_continue)`, installed NimBLE 1.4.x
NimBLEScan.h line 65) compiles in all three envs, and the ring-buffer
callback contract (decode+enqueue on the BLE task, all mutation on the loop
task) is enforced by construction in main.cpp.

## Supervisor review round 2 — harness cap bug, M10, untracked frames

A supervisor-driven re-check exposed a TEST-INFRASTRUCTURE defect with
security-review consequences: `tests/host/main.cpp` capped registration at
64 cases and SILENTLY dropped the rest. Five tests (quadrant-slot order,
key edges, both release tests and one more) had NEVER RUN; earlier
"green" claims for them were vacuous. The cap is now 256 with a LOUD
failure on overflow, and all 69 cases run.

| Mutation | Result |
|---|---|
| M10: release bound-guard made dead (`false &&`) | FAIL `host/ui_release_refuses_bound_and_out_of_range` — observed only after the harness cap fix (the test had never run before); restored → PASS |

Additional fixes from this review round: `gUntrackedFrames` is labelled
per rejected FRAME (not unique sensors) in console + JSON; `gDroppedFrames`
is read through a mux-guarded helper; `gScanComplete` is task-shared
volatile bool set by the NimBLE completion callback and consumed on the
loop task; the scan remains passive-only and callback work remains
non-blocking (enqueue only).

## TPMS-004 — automated mutation run (tools/mutate.py, 2026-11-28)

Every mutant is applied to a temp copy of the repo, built and run; a mutant
SURVIVES only if the named test still passes. The working tree is never
modified. Full run: `python3 tools/mutate.py`.

| Mutant | Site | Expected red test | Result |
|---|---|---|---|
| M11 | registry: bound rows protected from eviction | host_registry_bound_quiet_is_protected | KILLED |
| M12 | registry: eviction tie-break (`<=` -> `<`) | host_registry_eviction_tiebreak_deterministic | KILLED |
| M13 | registry: reject the all-zero identity | host_registry_unset_identity_refused | KILLED |
| M14 | identity: address type dropped from equality | host_registry_address_type_distinguishes | KILLED |
| M15 | store: CRC check removed | host_store_corruption_is_defaults | KILLED |
| M16 | store: version check removed | host_store_unknown_version_rejected | KILLED (regression recomputes the CRC, so only the version guard can reject the record) |
| M17 | store: wheel-range validation removed | host_store_invalid_entries_dropped | KILLED |
| M18 | sightings: event source hardcoded to advertisement | host_sightings_event_source_retained | KILLED |
| M19 | sightings: normal ring cap ignored | host_sightings_ring_keeps_first_drops_interior | KILLED |
| M20 | sightings: RSSI-delta threshold broken | host_sightings_rssi_delta_stores_event | KILLED |
| M21 | sightings: pinned devices evictable | host_sightings_pinned_never_evicted | KILLED |
| M22 | sightings: unpinned raw bytes persisted | host_sightings_persisted_payload_excludes_unpinned_raw | KILLED |
| M23 | diag: allowlist widened to every non-none request | host/diag_forbidden_values_refused | KILLED |
| M24 | controller: enter on a bound row opens ASSIGN | host/ui_enter_bound_opens_big | KILLED |
| M25 | controller: release stores the position, not the index | host/ui_release_stays_on_its_registry_row | KILLED |
| M26 | display: strongest marker off by one | host/display_discover_strongest_marker | KILLED |

Result: 16/16 killed. M16 initially survived because the corruption test
mutated the version byte without recomputing the CRC (masking the missing
guard); the dedicated regression now recomputes the CRC and kills it.
