# TPMS-001 — passive TPMS telemetry vertical slice

## Why

The project intent (`TPMS-BRIEF.md`) makes tyre **battery voltage** a primary
outcome, with pressure and temperature as supporting measurements, and forbids
fabricated values. Nothing exists yet: the repository is still in template
state.

The first slice must therefore answer one question honestly and with evidence:
*can a passive listener obtain a complete, attributable measurement from a
Tesla-protocol TPMS sensor, and can we prove the decode is right before any UI
or hardware claim is made?*

## What changes

A thin vertical slice, serial-first:

```
raw BLE advertisement (host: BlueZ passive scan)
  -> preserved verbatim, with receipt time and source
  -> Tesla 0x022B manufacturer payload extracted
  -> strict frame validation (length, status, plausibility)
  -> decode: pressure (kPa gauge), temperature (°C), battery (mV)
  -> sensor state (link seen vs. measurement seen)
  -> one serial line: value, unit, source, age, freshness, unavailable
```

## Why this shape

- **Serial before display.** The brief gates UI on a verified measurement path.
  A serial reporter proves the data path without spending the slice on pixels,
  and is the artefact that survives into firmware.
- **Decode before transport.** The decoder, state model and reporter are pure
  C++ with no Arduino or BLE dependency, so they are testable on the host and
  reusable unchanged on the device. Transport is the thin, replaceable part.
- **Reject over guess.** Sleep frames, short frames and implausible pressures
  produce *no numeric reading*, never zero. Fabrication is a correctness bug,
  not a UX gap.
- **No GATT.** The upstream research shows a GATT connection is what a car
  does, but the brief and this run's constraints require approval before any
  active connection. Passive advertisement ingestion only.

## Deliberate non-goals (this change)

- Display UI, wheel assignment, SD/CSV history, trends, min/max/median.
- Battery percentage, remaining life or any low-voltage threshold: no
  validated chemistry/discharge model, so the brief forbids it.
- GATT/TPData reads, bonding, enrolment, writes of any kind.
- Flashing hardware, LoRa, Wi-Fi, mesh, cloud, Tesla API, extra hardware.
- Any claim of physical acceptance. Hardware outcomes stay pending.

## Evidence boundary

Software acceptance is provable here. Physical acceptance (the owner's actual
sensor voltage, compared with an independent gauge) is **not**, and is recorded
as pending rather than inferred from compilation or from upstream captures.

Upstream references are used as protocol evidence only, both MIT-licensed:

| Reference | Commit | Use |
|---|---|---|
| `anufryieu/tesla-tpms-ble` | `dd5cd70` | payload layout, decode rules, one real captured sleep frame, GATT findings (not implemented) |
| `cunzulatu/Tesla_BLE_TPMS` | `4ac6018` | original ESP32 fit (legacy profile); pressure/temperature hypotheses |

No upstream source is copied. The decode rules are reimplemented against the
documented field layout and cross-checked differentially against the MIT
reference implementation by pinned commit.
