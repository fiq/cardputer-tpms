---
axis: product
---

# Domain — what this software believes about tyres

- **Sensor** — a battery-powered in-wheel unit speaking the Tesla BLE protocol
  over company id `0x022B`. Its address is not its identity and is never
  committed raw; exports use sequential pseudonyms.
- **Heard vs. measured** — a sleep frame proves the sensor is alive and near;
  it is not a measurement. Only an awake frame with valid measurement bytes
  counts as measured. Freshness is computed from the last *measurement*, never
  from the last advertisement.
- **Battery voltage (primary outcome)** — tyre-sensor cell voltage in
  millivolts. From the advertisement this is a hypothesis; from the deferred
  `TPWheelUnitInfo` diagnostic it is a typed field verified only against
  synthetic gist-schema bytes. It is distinct from the Cardputer's own
  battery, and it is never shown as a percentage or remaining life.
- **Sleep** — status byte below `0x05`. Measurement bytes after it, if
  present, are stale leftovers, not readings.
- **Missing** — never heard, or never measured; rendered as a state word,
  never as zero.
- **Unavailable** — a field the frame did not carry; a word, never a number.
- **Awake window** — first-to-last awake frame of a trip; sensors are expected
  to measure only while the wheels are turning, and testing is stationary-only
  by rule (never operate the capture tool while driving). Advertisement
  volume, sleep and awake counts per unit are the evidence for judging
  whether the passive advertisement path can deliver measurements at all.
- **Identity** — company id alone is not identity: Tesla vehicles and phone
  keys share `0x022B`. A shape check (short sleep frame, or full frame with a
  plausible 1500–4300 mV cell voltage) rejects non-sensor frames.
