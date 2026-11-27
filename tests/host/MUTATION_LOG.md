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
