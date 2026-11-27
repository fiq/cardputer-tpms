# Cardputer UI — information architecture and layout specification

**Status: design only.** Nothing here is implemented. The UI gate (ADR-002)
must pass first: **at least 3 awake frames from the owner's own sensor,
decoded millivolts within 1500–4300, stable within ±50 mV across those
frames, seen on at least 3 of 4 distinct sensors.** No part of that rule has
been met — no awake frame from a real sensor has ever been observed in this
project. No independent reference reading is claimed: a sealed in-wheel
sensor has no independent voltmeter, and wheel *positions* are not yet
assignable, so the gate counts distinct sensors.

Screen: 240×135 ST7789, landscape. Design goal: glanceable tyre state from
arm's length, large legible type, no number that the data does not support.

## Type scale

| Role | Size | Notes |
|---|---|---|
| Primary value (pressure) | 40 px | one decimal, e.g. `42.1` |
| Unit label | 12 px | trailing, muted |
| Secondary (temp/battery) | 20 px | |
| Tertiary (RSSI, age) | 12 px | |
| Status words | 14 px | uppercase, high contrast |

Minimum interactive text 14 px; primary values dominate by design so a
missing or stale state can never be misread as zero.

## Four-wheel grid (main view)

```
┌───────────────────────────────────────────────┐
│ FL                        42.1 psi      FR    │
│ │ 22.0°C  3.05V   │  22.4°C  3.12V           │
│ ● fresh         │  ◐ stale 14m               │
├───────────────────────────────────────────────┤
│ RL                        41.8 psi      RR    │
│ │ 21.8°C  3.01V   │   — unavailable           │
│ ● fresh         │  ○ missing                  │
├───────────────────────────────────────────────┤
│ tyre batt ▮▮▮▮▯  device batt ▮▮▮▮▮  ● 2 awake │
└───────────────────────────────────────────────┘
```

- Slot quadrants map FL/FR/RL/RR after **manual wheel assignment** (a menu
  action binding a sensor pseudonym to a position — not shipped).
- Visual states, all distinct in shape *and* colour (colour-blind safe):
  - `● fresh` — measurement inside the window
  - `◐ stale <age>` — measurement exists, older than the window
  - `○ missing` — never measured (sleep-only or silent)
  - `☾ asleep` — heard recently, no measurement ever
- A slot with no battery field renders `battery=unavailable`, never `0.00 V`.

## Sensor detail view (select a slot)

```
┌───────────────────────────────────────────────┐
│ FL  unit-0003              ● fresh      ←    │
│ pressure  42.1 psi   (raw 390)                │
│ temp      22.0 °C    (raw 72)                 │
│ battery   3.05 V     (3050 mV)                │
│ RSSI −62 dBm   age 4 s   last seen 1 s        │
│ activity: 120 adverts · 118 sleep · 2 awake   │
│ awake window 3 s   first seen 12 m ago       │
└───────────────────────────────────────────────┘
```

Raw fields are shown beside converted values so a calibration dispute is
always resolvable on-device. The `source=` of every value (advertisement /
diagnostic-replay) is shown.

## Battery separation

Tyre-sensor battery and Cardputer battery are never co-plotted and never
share a glyph or axis. The status bar uses `tyre batt` (min across measured
slots) and `device batt` (host fuel gauge) with distinct labels. No
percentage is computed for tyre cells — millivolts only — until a validated
chemistry/discharge model exists.

## Activity/diagnostic view

Per-slot counters exactly as the serial reporter emits them: advertisement,
sleep, awake and rejected counts, first/last seen, awake window. This view is
the evidence base for deciding whether the passive advertisement path can
ever deliver measurements for these sensors, and it is where the UI gate's
"3 awake frames" evidence would be read from.

## Non-goals carried into the UI

- No wheel-position inference from RSSI or rotation (manual assignment only).
- No trends, history, min/max/median until SD storage ships.
- No percentage or remaining-life for tyre batteries.
- No low-voltage alarm threshold: unsupported until a validated model exists.
