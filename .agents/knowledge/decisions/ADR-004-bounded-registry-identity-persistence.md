---
id: ADR-004
type: decision
title: Bounded sensor registry with identity persistence and replayable sightings
status: proposed
summary: A bounded 32-sensor registry (stable identity, assigned sensors protected, deterministic longest-unheard-unbound eviction) replaces the four-slot bottleneck; wheel assignments persist by sensor identity (address AND type) in a versioned CRC record over an injectable adapter; a bounded replayable sightings log pins assigned sensors and redacts addresses on public export; the diagnostic request allowlist is reduced to PRESSURE_TEMPERATURE so NEW_SENSOR_INFO (enrolment public-key reply) can never be encoded or sent.
owners: [tech-lead, architect]
tags: [adr, registry, persistence, sightings, privacy, diagnostics, honesty]
relates_to:
  - ADR-002
  - ADR-003
  - CON-001
  - DOM-001
decisions:
  - bounded_registry_separate_from_bindings
  - identity_is_address_and_type
  - assignments_persist_versioned_crc_adapter
  - sightings_bounded_pinned_replayable
  - redaction_on_public_export
  - diag_allowlist_pressure_temperature_only
risks:
  - firmware persistence and sightings snapshots are compile-verified only; first flash remains owner-gated
  - redaction protects addresses, not telemetry; public exports still need owner review
  - the sibling repository is actively changing; guidance was snapshotted read-only on 2026-11-28
evidence:
  - specs/changes/TPMS-004-registry-persistence/change.toon
  - docs/decisions/0004-bounded-registry-identity-persistence.md
  - tests/host/MUTATION_LOG.md
---
