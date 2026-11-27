---
axis: product
---

# Operations

## Observability

The slice's observability is the serial line plus activity counters
(`PROJECT_PROFILE.toon` decision `observability_from_specialise`): one
self-describing line per slot event (value, unit, source, age, freshness,
`unavailable` for absent fields) and a per-slot activity line every 30 s on
the device (advertisement, sleep, awake, rejected counts, awake window). On
the host the same output is produced by `project run`. There is no network,
display or log shipping in this slice; reading device serial output requires
owner approval (serial-port access is gated). Correlation between an
observation and its raw frame is by slot index plus the preserved raw bytes in
the replay/capture records.

## Passive capture (host)

```sh
python3 tools/tpms_capture.py capture --interface hci0 --duration 60 \
    --out captures/session.jsonl
```

Passive by construction: `hcitool lescan --passive` (the controller listens,
transmits nothing) while `btmon` observes the advertising reports. No GATT,
no connection, no scan request. Addresses are never written to the capture;
units get sequential pseudonyms (`unit-0001`, …). Real captures stay local
and uncommitted. Convert an existing btmon dump with the `parse` subcommand.

## Export for fixtures

```sh
python3 tools/tpms_capture.py export captures/session.jsonl --out fixture.jsonl
```

Removes any address/name fields, enforces sequential pseudonyms, adds
`"label": "synthetic"`, and fails if any MAC-like string survives. Only
labelled synthetic fixtures may be committed; a fitness function enforces it.

## Replay a capture through the serial reporter

```sh
.agentic-template/bin/project run            # built-in labelled synthetic demo
build-host/apps/tpms_replay/tpms_replay captures/session.jsonl
```

## Firmware build (build only — flashing gated)

```sh
nix develop
export PLATFORMIO_CORE_DIR=/tmp/opencode/pio-core
cd firmware && pio run -e cardputer
```

See `docs/runbooks/firmware-build.md` for the size report (RAM 9.1%,
flash 15.3%), the board-target fallback and the three-attempt LDF evidence.

**Flashing and serial-port access require explicit owner approval.** There is
deliberately no upload command in the runbook, and no agent session may run
one. The board revision of the owner's unit is unconfirmed against M5Stack
documentation.

## Diagnosing "no measurements"

1. Read the activity lines: are advertisements arriving at all?
2. Sleep-only counters with zero awake counts mean the sensor is heard but
   never measured — expected while parked; the upstream evidence suggests
   these units may only measure while the wheels are turning.
3. Testing is STATIONARY ONLY: never operate the capture tool while driving.
   If awake frames never appear in a stationary session, that does not prove
   the path undeliverable (rotation may be required); use a spare sensor off
   the wheel, or revisit the owner-approved diagnostic path, which is not
   implemented.
