# Cardputer TPMS — project intent

Build a standalone MIT-licensed offline diagnostic firmware for my M5Stack Cardputer Mesh Kit (verify ADV/Stamp-S3A board revision against official documentation), for my 2022 Tesla Model 3. Read the sensors directly over BLE, not through the vehicle API. Battery voltage is a primary outcome. Preserve the agentic template's operating contract; specialise it through its normal startup/init workflow, not a replacement AGENTS.md.

## Outcomes and scope
- First vertical slice: discover my sensors, preserve raw frames locally, decode actual voltage (mV), pressure and temperature where available, and emit serial output with freshness and source. No fabricated values.
- Next: 240x135 display with four manually assigned wheel positions, live pressure/temperature/voltage, sensor detail, RSSI, status, last seen and missing/stale indicators. Separate Cardputer battery from tyre battery.
- Later: microSD CSV history, min/max/median voltage, temperature-aware trends and cross-sensor comparisons. No percentage or remaining life without a validated chemistry/discharge model. No unsupported low-voltage threshold.
- No GhostBLE dependency, cloud, Tesla API, LoRa, Wi-Fi, container deployment or additional hardware in MVP. Keep GNSS optional for time only. No location or sensor identifiers in public fixtures; redact or synthesize and label them.

## Evidence and references
- Hardware: https://docs.m5stack.com/en/core/Cardputer_Mesh_Kit
- Hardware SDK: https://github.com/m5stack/M5Cardputer
- C++ reference: https://github.com/cunzulatu/Tesla_BLE_TPMS
- Protocol reference candidate: https://github.com/anufryieu/tesla-tpms-ble
- BLE: https://github.com/h2zero/NimBLE-Arduino
- Toolchain: https://wiki.nixos.org/wiki/Platformio and https://docs.platformio.org/
- Template: https://github.com/fiq/agentic-team-project-template

Verify links, exact commits, licences, protocol fields, sensor variants and upstream test vectors before reuse. Preserve notices; do not copy incompatible code into MIT project. Earlier discussion suggests Arduino 2.x/3.x mismatch and passive versus GATT differences; treat these as hypotheses to verify, not facts. Do not assume manufacturer ID alone proves sensor identity.

## Delivery sequence / gates
1. Run `.agentic-template/bin/project startup`, confirm AGENTS.md read from disk; run `project init` using full path. Follow template calibration, right-sizing and spec workflow. Record assumptions/unknowns in profile, ADRs and knowledge graph; keep handoff current. Single lead with fallback checklist, constrained budget. No Codex; NeuralWatt first, Claude only with approval. Avoid persistent teams.
2. Discover actual BLE packets using existing Linux/BlueZ tooling or minimal Cardputer scanner. Start passive. Stop before UI if there is no verified measurement path. Ask before any active GATT connection; prefer spare sensor, never interfere with installed sensors or vehicle TPMS, never write/configure/enrol. Do not test while driving.
3. Nix-first dev shell with PlatformIO, host C++ compiler and serial tools. Verify official Mesh Kit example builds, pin dependencies and lockfile, resolve SDK compatibility. Do not modify global NixOS configuration without approval. Use native test and target environments. Establish project lint/test/build commands through template specialisation.
4. Pure C++ decoder and small sensor state model behind BLE adapter. Outside-in acceptance tests, upstream golden vectors and independent formula checks; reject truncated/unknown frames and distinguish sleep/no reading from zero. Test stale state, identity and units. Replay captured packets. Cross-compile firmware and report size. No hardware success claims from compilation alone.
5. Request approval before USB flash; preserve existing firmware/recovery path. Validate real telemetry against independent pressure reference and documented voltage decoding; serial logs first, then UI. Report actual tests and limitations. Add SD history only after real telemetry is proven; handle missing card, reboot, invalid clock and bounded memory.
6. Run template check/ready as appropriate, record evidence, update spec/handoff/wiki, commit locally. No remote creation or push unless I ask.

## Acceptance scenarios
- Given a valid reference packet, when decoded, then pressure, temperature and voltage match the verified reference within documented rounding.
- Given malformed, sleep or unknown packets, then no false numeric reading is emitted.
- Given a stale or missing sensor, then the UI does not imply a fresh measurement.
- Given a verified real sensor, then its actual voltage is displayed with source and measurement age; if unsupported explicitly say unavailable.
- Given a missing SD card, then live monitoring continues.

## Budget
Initial discovery timebox 30 minutes; stop after three identical repair attempts and report evidence/next hypothesis. Target 2–3 hours for first usable implementation, not a promise. No new spend or Codex quota. Keep VRunnable priority. Ask only high-impact questions. Do not publish, flash, or initiate active sensor communication without approval.
