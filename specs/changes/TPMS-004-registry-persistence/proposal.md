# TPMS-004 — Bounded sensor registry, identity persistence, replayable sightings

Owner-directed scope (2026-11-28): implement the MicroPython sibling's
guidance in this C++ repository — read-only review of the sibling
(/home/raf/Code/github/m5/micropy/cardputer-tpms, actively changing; its
ADR-0003/0004, state.py, sightings.py, gatt.py and scrub tool were the
evidence sources). Four priorities: (1) replace the four-candidate
bottleneck with a bounded 32-sensor registry separate from the four wheel
bindings; (2) persist wheel assignments by sensor identity (address AND
address type) with versioned, corruption-safe handling; (3) a bounded
replayable sightings log with raw bytes, RSSI, timestamps, provenance and
counts, assigned sensors pinned, and redaction on public export; (4)
reconcile the diagnostic schema — NEW_SENSOR_INFO is not a battery query
and is excluded from any request allowlist, PT framing is reference
guidance only, and only the typed WheelUnitInfo decode exists.

## Why

TPMS-003 left three acknowledged gaps, all now owner-authorized to close:

- **Four-candidate bottleneck**: the firmware tracks at most four sensor
  slots. A late real sensor arriving after four fresh unbound neighbours
  was rejected outright (starvation), with manual `release` as the only
  recovery. The sibling's 32-sensor registry with labelled-sensor
  protection and longest-unheard unlabelled eviction removes the
  starvation class entirely.
- **Session-only bindings**: a reboot cleared every wheel assignment.
  The sibling persists wheel→address bindings by identity and survives
  corrupt files by treating them as absent.
- **No replayable evidence**: a captured session could not be replayed
  offline. The sibling's bounded two-tier sightings log (per-device
  summary + pinned event rings retaining raw advert bytes) captures
  enough to re-decode and recreate behaviour offline without unbounded
  RAM, and its scrub tool keeps real MAC addresses out of public
  fixtures.
- **Diagnostic schema drift**: the C++ `DiagRequest` enum still listed
  `new_sensor_info` as an encodable request. The sibling's ADR-0002/0004
  established that NEW_SENSOR_INFO's reply is the sensor public key used
  for enrolment and carries no battery value: it must never be sendable.

## What changes

- Core: `SensorIdentity` (6-byte address + BLE address type),
  `SensorRegistry` (32 bounded entries, stable first-sighting pseudonyms,
  assigned sensors never evicted, longest-unheard unbound sensor evicted
  deterministically), `WheelAssignment` re-bound to registry indices.
- Core: `AssignmentStore` — versioned record with CRC32, validated
  fields, corruption-safe (bad data = defaults, never a crash), over an
  injectable `StorageAdapter`; written only when the committed set
  changes (no flash churn).
- Core: `Sightings` — bounded per-device summaries + event rings
  retaining raw bytes, RSSI, timestamps, awake flag, provenance and
  counts; assigned sensors pinned with larger rings and never evicted;
  first-event retention; heartbeat/RSSI-delta/value-change sampling;
  deterministic JSONL export and scrub (addresses remapped to stable
  synthetic locally-administered ones).
- Core: `DiagSession`/`encode_tpdata_request` allowlist reduced to
  PRESSURE_TEMPERATURE only; `new_sensor_info` and
  `wheel_rotation_direction` stay documented as protocol-defined but
  are refused by the encoder (fail closed); the 8 reference PT framings
  are recorded as guidance constants, never transmitted.
- UI: DISCOVER becomes a stable browsable candidate list (up to five
  rows, N MORE count, scrolling through all sensors, strongest marker,
  wheel word only on operator-bound rows); the focused BIG view is
  reachable for bound sensors; two-enter confirm, undo, large legible
  voltage, signal-as-hint, both ages and no-false-identity are retained.
- Firmware: registry replaces the slot table, assignments persist
  across reboots via a Preferences-backed adapter, sightings snapshot
  to flash only when dirty, console and dashboard surface registry
  counts honestly.

## Evidence labels

- Host-tested: registry eviction/protection, assignment persistence
  round-trips (reboot, corrupt storage, identity types), sightings
  limits/replay/redaction, diagnostic forbidden values, controller
  browsing, display rows/bounds — mutation-proven by an automated
  mutation driver (tools/mutate.py).
- Compile-verified only: firmware storage adapter, registry/sightings
  wiring on device — physically unverified, not flashed.
- Not implemented by design: any radio diagnostic step (fail-closed),
  GATT transmission of any request, enrolment interaction, live use of
  any framing. Explicit owner approval remains mandatory before any
  live diagnostic session.

## Validation evidence

Software verification passed independently on the final tree
(`project lint`/`test`/`check`/`ready`, `tools/mutate.py` 16/16 killed,
all three PlatformIO environments SUCCESS): see
[`docs/validation/2026-11-28-tpms-004-independent.md`](../../../docs/validation/2026-11-28-tpms-004-independent.md).
Delivered SOFTWARE ONLY: nothing flashed, no live scan/GATT/hardware;
physical validation is pending and owner-gated (checklist in
`design.md` section 7).

## Non-goals

GATT connect/write of any request (including the PT read), wake
attempts, LF, web/Wi-Fi sightings upload, trends or battery percentage,
keyboard driver changes, hardware validation, flashing, release/tag.
