---
id: ADR-002
type: decision
title: Serial-first passive slice; UI gated on a verified live voltage
status: proposed
summary: The first vertical slice is a passive, host-verifiable telemetry path with strict decode rejection and a serial reporter; display UI is not implemented until the UI gate's pass rule is met with the owner's own sensors.
owners: [tech-lead, architect]
tags: [adr, right-sizing, gate, passive]
relates_to:
  - CON-001
  - DOM-001
decisions:
  - serial_first_passive_slice
risks:
  - the advert path may never yield a measurement for these sensors, making later UI work depend on an approved diagnostic path
evidence:
  - specs/changes/TPMS-001-passive-telemetry/plan.md
  - TPMS-BRIEF.md
---

# ADR-002 — Serial-first passive slice, UI gated

## Context

The brief's primary outcome is tyre battery voltage, with no fabricated values,
and it gates UI investment on a verified measurement path. No awake real frame
exists in this environment; the only real capture is a three-byte sleep frame.
Two decode paths exist: the passive advertisement (hypothesis, cheap, safe) and
the GATT diagnostic `TPWheelUnitInfo` (typed mV field, but requires an active
connection that this run forbids without approval).

## Decision

1. Build the smallest slice that turns *replayed or captured* bytes into an
   honest, attributable serial line: strict frame validation, decode with
   default and legacy profiles, sleep/malformed rejection, heard-vs-measured
   state, activity counters, and a replay CLI. Pure C++ core, no BLE or Arduino
   dependency, host-tested.
2. Passive scanning is the only transport in the slice, and passive *scan mode*
   (no scan requests transmitted) is an explicit gate with a static no-connect
   fitness function.
3. The `TPWheelUnitInfo` diagnostic is decoded from synthetic gist-schema bytes
   only, and is deferred evidence: reaching it live requires an approved active
   connection, which is out of scope.
4. UI is designed (information architecture, layout, type scale) but not
   implemented. The gate's pass rule: at least 3 awake frames from the owner's
   own sensor, decoded millivolts within 1500–4300, stable within ±50 mV across
   those frames, seen on at least 3 of 4 distinct sensors. No independent
   reference-reading clause is claimed: a sealed in-wheel sensor has no
   independent voltmeter, and wheel positions are not yet assignable.

## Consequences

- The slice is fully verifiable on the host without hardware claims.
- If awake advertisements are never observed, the serial path still delivers
  sleep/activity truth, and the UI decision is revisited against the diagnostic
  path with the owner's approval.
- Smaller architecture: no display driver, no SD, no history, no percentage
  battery model in this slice.

## Revisit when

- An approved live capture or diagnostic read produces real voltage evidence.
- Repeated awake frames are observed, or a wheel-position assignment scheme is
  agreed with the owner.
