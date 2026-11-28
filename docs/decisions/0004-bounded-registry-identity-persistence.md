# ADR-004 — Bounded sensor registry, identity persistence, replayable sightings

Date: 2026-11-28
Status: proposed (implemented host-tested + compile-verified; firmware persistence physically unverified)
Relates to: ADR-002, ADR-003, CON-001, DOM-001, TPMS-BRIEF.md

## Context

TPMS-003 left the firmware tracking at most four sensor slots: a late
real sensor arriving after four fresh unbound neighbours was rejected
(manual `release` recovery), assignments were session-only, and no
replayable capture existed. The owner directed implementing the
MicroPython sibling's guidance in this C++ repository (sibling reviewed
read-only, 2026-11-28): a bounded 32-sensor registry with
labelled-sensor protection (ADR-0003), identity-keyed assignment
persistence, a bounded two-tier sightings log with pinned wheels
(`sightings.py`), and a reconciled diagnostic allowlist in which
NEW_SENSOR_INFO is excluded because its reply is the sensor public key
used for enrolment (ADR-0002/0004).

## Decision

1. **Bounded 32-sensor registry, separate from the four wheel
   bindings.** Rows are stable first-sighting pseudonyms keyed by
   `SensorIdentity` (6 address bytes AND the BLE address type). A
   wheel-bound sensor is never evicted; when full, the longest-unheard
   unbound sensor is evicted deterministically (ties keep the lower
   index). The four-slot displacement policy (2-minute quiet) and its
   starvation class are deleted. Smoothed RSSI exists for display and
   the strongest marker only — never for identity, ordering of
   bindings, or eviction choice.
2. **Assignments persist by identity.** A versioned, CRC-protected
   record (`TPAS` v1: wheel, address type, 6 bytes per binding) over an
   injectable `StorageAdapter`; on device, an NVS `Preferences` blob.
   Any corruption (magic, version, CRC, invalid fields) yields defaults,
   never a crash; invalid entries are dropped individually when the rest
   validates. Writes happen only on committed assignment changes, so
   observation traffic never touches flash. Dangling bindings (sensor
   not yet re-heard) are legal and resolve when the sensor is seen.
3. **Bounded replayable sightings.** Per-device summaries plus bounded
   event rings retaining raw bytes, RSSI, timestamps, awake flag,
   decoded values and provenance; only valuable events stored (raw
   change, awake change, value change, ≥8 dB RSSI move, 30 s
   heartbeat); the first event is never dropped; assigned sensors are
   pinned (larger ring, never evicted); device eviction removes the
   least-recently-seen unpinned device; snapshots to flash at most
   every 30 s and only when dirty, with time rebase after reload. The
   log is best-effort and can never stall the scan path.
4. **Diagnostic allowlist reconciled.** Exactly PRESSURE_TEMPERATURE
   (TPDataRequest 35=1) is encodable. NEW_SENSOR_INFO (35=2) and
   WHEEL_ROTATION_DIRECTION (35=3) stay documented as
   protocol-defined but are refused by the encoder, `begin_request`
   and any staging path. The 8 reference PT framings are recorded as
   guidance constants with provenance, never transmitted. No radio
   diagnostic step exists (transport fail-closed); live use requires a
   proven offline protocol implementation AND explicit owner approval.
5. **DISCOVER is a stable browsable list** (five rows, N MORE, cursor
   scrolling, strongest marker) with the wheel word only on
   operator-bound rows; enter on a bound row opens the BIG focused
   view. Two-enter confirm, undo, esc, operator release, voltage
   primary, signal-as-hint, separated ages and no-false-identity are
   all retained.

## Consequences

- A busy car park can no longer lock out the owner's sensors; only the
  registry bound (32) limits tracking, and untracked frames are counted
  per frame, never as identities.
- The public export path (fixtures, dashboard) either redacts addresses
  deterministically (synthetic locally-administered MACs by first-seen
  order) or prints no address at all (dashboard uses pseudonyms).
- NVS writes are compile-verified only; the first flash of this
  firmware remains owner-gated. Flash wear is bounded by change-driven
  assignment writes and 30 s dirty-gated sightings snapshots.
- The sibling's wider GATT allowlist (genealogy, reset/notify stats) is
  deliberately not adopted: nobody has shown those requests
  non-mutating.

## Revisit triggers

- A proven offline VCSEC/PT framing implementation plus owner approval
  would reopen the live diagnostic path (unchanged gate).
- Evidence of flash wear or NVS failures on hardware would reopen the
  storage medium choice.
