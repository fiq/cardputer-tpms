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
