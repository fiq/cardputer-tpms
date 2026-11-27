---
axis: product
---

# Operations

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
   these units may only measure while driving.
3. If awake frames never appear across a drive, the passive advertisement
   path is undeliverable for these sensors; the owner-approved diagnostic
   path is the alternative, and it is not implemented.
