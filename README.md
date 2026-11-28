# cardputer-tpms

Offline, MIT-licensed TPMS diagnostic firmware for the M5Stack Cardputer
(ESP32-S3) that reads Tesla-protocol BLE tyre sensors **passively** and
reports pressure, temperature and tyre battery voltage with honest freshness.
Target vehicle: a 2022 Tesla Model 3. No Tesla API, no cloud, no Wi-Fi.

**What is proven here (software):** a pure C++17 decode core with 18 passing
host acceptance cases, a 27-vector differential cross-check against the
pinned MIT reference decoder, a replay CLI demonstration, a passive BlueZ
capture tool, and an ESP32-S3 firmware cross-compile (RAM 9.1%, flash 15.3%).

**What is NOT proven:** no awake frame from a real sensor has ever been
observed (the only real capture anywhere in the evidence is a three-byte
sleep frame); no voltage from a real tyre sensor has been measured; nothing
has been flashed; the owner's exact board revision is unconfirmed. Every
awake test vector is synthetic and labelled as such.

## Agent startup

Run `.agentic-template/bin/project startup` first in every session; it prints
the operating contract from disk. Then read `HANDOFF.toon` for current work
state, `TPMS-BRIEF.md` for the project intent and acceptance contract, and
`PROJECT_PROFILE.toon` for evidence-backed understanding.

## Documentation IA

- `TPMS-BRIEF.md` — project intent, scope, gates, budget (the acceptance contract)
- `KICKOFF.md` — the run's instructions
- `specs/` — living capabilities, in-flight change `TPMS-001`, archive
- `docs/intake/` — pinned external evidence (Synacktiv slide, gist schema, board revision)
- `docs/runbooks/` — firmware build + deploy runbook (deploy targets; flashing owner-gated)
- `docs/product/ui-information-architecture.md` — UI design, gated on live voltage
- `docs/decisions/` — ADRs
- `docs/wiki/` — method (inherited) and product (this project) pages
- `.agents/knowledge/` — knowledge graph: CON-001 (protocol evidence), DOM-001 (domain), ADR-002 (serial-first decision)

Run `.agentic-template/bin/project docs` for the full map.

## Context store

The repository is the context store: structure (architecture, commands),
lineage (decisions, unknowns, knowledge links), behavior (specs, tests,
observed runtime) and conformance (repo checks, CI gates, fitness
functions). See `docs/context-store.md`. Two architecture fitness functions
are wired into `project check`: `passive-only` (no connection/client
construct anywhere in `core/`, `firmware/`, `apps/`, `tools/`, plus a
positive `setActiveScan(false)` check) and `fixture-labelling` (every
committed fixture must be labelled synthetic).

## Run locally

```sh
nix develop                        # cmake, gcc, bluez, platformio
.agentic-template/bin/project lint   # warnings-as-errors build + fitness functions
.agentic-template/bin/project test    # ctest host suite + capture-tool tests
.agentic-template/bin/project build   # host build (TPMS_BUILD_FIRMWARE=1 adds ESP32-S3)
.agentic-template/bin/project run     # replay the synthetic capture through the serial reporter
python3 tools/tpms_capture.py capture --duration 60   # passive BlueZ scan (lescan --passive + btmon)
```

Firmware: `TPMS_BUILD_FIRMWARE=1 .agentic-template/bin/project build`
(see `docs/runbooks/firmware-build.md`; build only). Deploy to the device:
`.agentic-template/bin/project deploy cardputer` — owner-gated, two layers
(script variable + OpenCode permission ask).

## Run with containers

Not applicable: embedded firmware project with no deployable service. The
compose file intentionally defines no services, and `project image` /
`image-test` are marked not applicable.

## Tests

- `tests/host/` — C++17 acceptance suite mapped one-to-one to the `TPMS-001`
  spec scenarios (S1–S20); prints `PASS <test_id>` per case.
- `tests/fixtures/differential_vectors.tsv` — 27 synthetic vectors whose
  expected values were produced by the pinned MIT reference decoder
  (`anufryieu/tesla-tpms-ble@dd5cd70`, sha256 recorded in the file header).
- `tools/tests/test_capture.py` — capture-tool unit tests (passive mode,
  pseudonymising export).
- Mutation evidence: `tests/host/MUTATION_LOG.md`.
- Physical acceptance is **pending** and separately tracked in `HANDOFF.toon`.

## Configuration and environment variables

| Variable | Purpose |
|---|---|
| `TPMS_BUILD_FIRMWARE=1` | include the ESP32-S3 cross-compile in `project build` |
| `TPMS_ALLOW_FLASH=1` | owner approval required by `project deploy`; agents are separately held at the OpenCode permission layer |
| `PLATFORMIO_CORE_DIR` | writable PlatformIO cache (default `/tmp/opencode/pio-core`) |

No secrets are required. No `.env` is used.

## Infrastructure and deployment state

- Local topology: Nix dev shell; host build via CMake; device build via PlatformIO.
- Deployment target: the Cardputer's flash. One deploy contract:
  `project deploy` (`nix run .#deploy` routes through it). Two gate layers:
  the script refuses without `TPMS_ALLOW_FLASH=1` (and says so), and
  `opencode.jsonc` harness permissions prompt a human for flash-shaped
  agent-run shell commands (best-effort matching, not a security boundary —
  see `docs/runbooks/firmware-build.md` section 8).
- IaC: not applicable.
- CI (`.github/workflows/ci.yml`) runs check, lint, test, build, ready and
  self-test through repository commands only.

## Deliberate non-goals

- Display UI implementation (gated on verified live voltage — see
  `docs/product/ui-information-architecture.md` for the design and the pass rule)
- SD/CSV history, trends, min/max/median
- Battery percentage or remaining life (no validated chemistry model)
- GATT connection, `TPDataRequest`, bonding, enrolment, any write
- Tesla API, cloud, Wi-Fi, LoRa, mesh, additional hardware
- Flashing or serial-port access without owner approval

## Important decisions and documentation links

- ADR-002 / `docs/decisions/0002-serial-first-passive-slice.md` — serial-first
  passive slice; UI gated on a live voltage pass rule.
- `CON-001` — pinned protocol evidence, facts strictly separated from
  inferences (gist revision `9407e8d0…`; no licence stated upstream, so only
  field numbers are recorded, not vendored text).
- `specs/changes/TPMS-001-passive-telemetry/` — the delivered change with its
  plan, gates and acceptance map.
- `PROJECT_PROFILE.toon` — full decision, unknown and rejected-option record.
