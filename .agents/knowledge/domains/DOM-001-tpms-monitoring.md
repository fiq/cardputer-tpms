---
id: DOM-001
type: domain
title: Tyre pressure monitoring domain model
status: proposed
summary: Domain concepts for passive TPMS telemetry; distinguishes hearing a sensor from measuring with it, and treats battery voltage as a primary outcome that is not yet physically verified.
owners: [product-owner, tech-lead]
tags: [tpms, domain, battery, voltage, freshness]
relates_to:
  - CON-001
decisions: []
risks:
  - battery percentage or remaining life is forbidden until a chemistry/discharge model is validated
  - an awake advertisement may never be observed from these sensors, making the advert path undeliverable
evidence:
  - TPMS-BRIEF.md
---

# Tyre pressure monitoring domain

- **Sensor** — a battery-powered in-wheel unit speaking the Tesla BLE protocol
  over company id `0x022B`. Its address is not its identity and must not be
  committed raw.
- **Heard vs. measured** — a sleep frame proves the sensor is alive and near; it
  is not a measurement. Only an awake frame with valid measurement bytes counts
  as measured. Freshness is computed from the last *measurement*, never from the
  last advertisement.
- **Battery voltage (primary outcome)** — tyre-sensor cell voltage in
  millivolts, from the advertisement (hypothesis) or from the deferred
  `TPWheelUnitInfo` diagnostic path (synthetic evidence only). It is distinct
  from the Cardputer's own battery and must never be shown as a percentage or
  remaining life.
- **Sleep** — status `< 0x05`; measurement bytes after it, if present, are
  stale leftovers, not readings.
- **Missing** — never heard, or never measured; must not be rendered as zero.
- **Unavailable** — a field the frame did not carry; reported as a word, never
  as a number.
- **Awake window** — the interval between the first and last awake frame of a
  trip (sensors are expected to measure only while the wheels turn, and
  testing is stationary-only by rule — never operate the capture tool while
  driving); advertisement volume and awake counts are the evidence needed to
  judge whether the passive advert path can deliver measurements at all.
