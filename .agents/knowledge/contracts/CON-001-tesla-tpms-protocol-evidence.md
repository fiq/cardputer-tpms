---
id: CON-001
type: contract
title: Tesla-protocol TPMS evidence base
status: proposed
summary: Pinned upstream evidence for Tesla TPMS BLE decoding; every claim is separated into observed fact versus inference, because no awake real frame exists in this environment.
owners: [tech-lead]
tags: [tpms, ble, protocol, evidence, tesla, protobuf]
relates_to: []
decisions:
  - serial_first_passive_slice
risks:
  - pressure and temperature encodings are fitted hypotheses, not vendor specification
  - VCSEC envelope, signing or session framing around the diagnostic reply is unknown
  - gist field numbers come from a phone app version, not from sensor firmware
evidence:
  - docs/intake/2026-11-27-synacktiv-slide14.txt
  - docs/intake/2026-11-27-gist-vcsec-proto-excerpt.md
  - specs/changes/TPMS-001-passive-telemetry/plan.md
---

# Tesla-protocol TPMS evidence base

## Observed facts (each pinned)

| Source | Pin | Fact |
|---|---|---|
| anufryieu/tesla-tpms-ble (MIT) | commit `dd5cd70`, fetched 2026-11-27 | BLE advertisement carries a manufacturer-specific element (AD type `0xFF`) with SIG company id `0x022B` (Tesla, Inc.). Manufacturer payload layout after the company id: offset 0 unknown, 1 unknown/counter, 2 status, 3–4 pressure uint16 LE, 5 temperature uint8, 6–7 battery mV uint16 LE. Status `< 0x05` means asleep. One real captured sleep frame `01 fe 03`. Their GATT path reports pressure works; their report saw no awake advertisement from the fitted units (2 advert events in 3 hours). |
| cunzulatu/Tesla_BLE_TPMS (MIT) | commit `4ac6018`, fetched 2026-11-27 | original ESP32 fit: `psi = (raw - 100) / 7`, `degF = raw - 1`, flagged approximate by its author. |
| Synacktiv, Hexacon 2024, "0-click RCE on Tesla Model 3 through TPMS sensors", slide 14 | URL https://www.synacktiv.com/sites/default/files/2024-10/hexacon_0_click_rce_on_tesla_model_3_through_tpms_sensors_light.pdf, fetched 2026-11-27, page 14 | a pretty-printed standard reply from a TPMS unit is displayed: `TPWheelUnitInfo { TIAppCRC: "[..]", MLXAppCRC: "[..]", batteryVoltage_mV: 3011 }`. No bytes, tags or envelope are shown. |
| erwin314 VCSEC proto gist | revision `9407e8d037bec246aa148912febf573c6bff46cc` (2022-04-02), fetched 2026-11-27 | proto3 text stated to be pulled from the Tesla Android app 4.4.4: `TPDataRequest_E { NONE=0; PRESSURE_TEMPERATURE=1; NEW_SENSOR_INFO=2; WHEEL_ROTATION_DIRECTION=3 }`; `TPWheelUnitInfo { TIAppCRC=1 (bytes); MLXAppCRC=2 (bytes); batteryVoltage_mV=3 (uint32) }`; request carried in `ToTPWheelUnitMessage.TPDataRequest` (field 35). Upstream research places the request on characteristic `0212` with the reply as an indication on `0213`. |

## Inferences (hypotheses, unproven on this owner's sensors)

- An awake advertisement carries battery millivolts at offsets 6–7 and pressure
  as absolute kPa; temperature is °C + 50.
- A real TPMS unit will answer a `NEW_SENSOR_INFO` request with a
  `TPWheelUnitInfo` whose field 3 is battery millivolts.

## Explicit non-evidence

- No awake real frame exists anywhere in this environment. Every awake-vector
  fixture in this repository is synthetic and labelled so.
- The 3011 mV slide value is rendered text on a slide, not captured bytes.
- Company id `0x022B` is shared with Tesla vehicles and phone keys; it is not
  sensor identity. A shape check is required.

## Reuse terms

`anufryieu/tesla-tpms-ble` and `cunzulatu/Tesla_BLE_TPMS` are MIT-licensed; both
notices are preserved in their upstream repositories. No upstream source is
copied into this repository; decode rules are reimplemented from the documented
field layout above and cross-checked differentially against the pinned MIT
reference decoder.
