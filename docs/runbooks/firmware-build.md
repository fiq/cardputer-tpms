# Runbook — firmware build (Cardputer, passive TPMS)

Status: **build-only slice**. This runbook cross-compiles and sizes the
firmware. It deliberately contains no upload or flash step. Flashing needs
explicit owner approval.

## 1. Enter the development shell

```sh
nix develop
```

The repository dev shell now provides PlatformIO: `flake.nix` is lead-owned and
puts `pio` on `PATH` inside `nix develop` (alongside git, jq, python3 and
ripgrep).

```sh
pio --version   # PlatformIO Core
```

If you are on a checkout that predates the `flake.nix` change, the pinned
Nix-store binary used for the size measurement below remains an equivalent
fallback:

```sh
/nix/store/8914c781viasp2q21gdvf6n7jsxl9mvr-platformio-6.2.0/bin/pio --version
# PlatformIO Core, version 6.2.0
```

## 2. Build (no upload, no serial port)

PlatformIO needs a writable core directory. Keep it outside the repository so
no package cache or build output can be committed:

```sh
export PLATFORMIO_CORE_DIR=/tmp/opencode/pio-core
mkdir -p "$PLATFORMIO_CORE_DIR"

cd firmware
pio run -e cardputer
```

First run downloads the `espressif32` platform and the Xtensa toolchain
(hundreds of MB). Later runs are offline and incremental. Build artefacts land
in `firmware/.pio/`, which is git-ignored.

Expected tail of a successful build (exact numbers from this tree are recorded
in section 6):

```text
RAM:   [=         ]   x.x% (used xxxxx bytes from 327680 bytes)
Flash: [==        ]   x.x% (used xxxxxx bytes from 8388608 bytes)
```

## 3. Board target and the fallback

`firmware/platformio.ini` requests `board = m5stack-cardputer` first. The
official `espressif32` platform **6.13.0 has no such board id**; the observed
error was:

```text
UnknownBoard: Unknown board ID 'm5stack-cardputer'
```

Per the task's fallback rule the environment therefore uses:

```ini
board = esp32-s3-devkitc-1
```

with no `-DBOARD_HAS_PSRAM` and `board_build.arduino.memory_type` left at the
platform default. This target is an ESP32-S3 with 8 MB flash, no PSRAM, which
matches the documented Cardputer-Adv / Stamp-S3A (ESP32-S3FN8, 8 MB flash).
M5Stack's own PlatformIO snippet for the Cardputer Mesh Kit also uses
`board = esp32-s3-devkitc-1` (see
`docs/intake/2026-11-27-cardputer-board-revision.md`).

This is a build-target fallback only. Board revision and flash compatibility of
the owner's unit remain unverified.

## 4. Reusing `core/` without copying it

The core is built from its single source of truth by four one-line forwarding
translation units in `firmware/src/`:

```cpp
// firmware/src/tpms_core_state.cpp
#include "../../core/src/state.cpp"
```

with `-I../core/include` on the compile path. Nothing is copied and
`core/include` / `core/src` are not modified.

**Evidence of the abandoned alternative (three attempts, then stopped per the
three-strike rule):** PlatformIO's library discovery
(`lib_extra_dirs = ../` with `library.json` in `core/`, with and without
`lib_deps = ../core` and `lib_ldf_mode = chain+`) resolved the headers but
never linked the core's `.cpp` files — the linker failed with
`undefined reference to tpms::SensorSlot::SensorSlot(...)` while
`.pio/libdeps/cardputer/tpms_core/` held only `include/` and `library.json`,
never `src/`. The forwarding-TU approach is deterministic and keeps one source
of truth.

`core/library.json` is retained for documentation of the library shape.

## 5. Dependency pins

| Dependency | Pin | Why |
|---|---|---|
| `platform` | `espressif32@^6.9.0` (resolved 6.13.0) | official platform; Arduino core 2.x |
| `h2zero/NimBLE-Arduino` | `^1.4.3` (resolved in build log) | 2.x requires Arduino core 3.x, which the official platform does not ship |
| `framework` | `arduino` | Cardputer toolchain |

Deviation from the suggested NimBLE `^2.1.0` is deliberate and evidence-based:
the resolved official platform uses the Arduino core 2.x/ESP-IDF 4.4 line, on
which NimBLE-Arduino 2.x does not build. The adapter uses the 1.4 callback API
(`NimBLEAdvertisedDeviceCallbacks::onResult`).

## 6. Size report

Actual output of `pio run -e cardputer` on this tree
(PlatformIO 6.2.0, espressif32 6.13.0, NimBLE-Arduino 1.4.3,
`board = esp32-s3-devkitc-1`), 2026-11-27:

```text
RAM:   [=         ]   9.1% (used 29816 bytes from 327680 bytes)
Flash: [==        ]   15.3% (used 510137 bytes from 3342336 bytes)
Successfully created esp32s3 image.
========================= [SUCCESS] Took 6.32 seconds ==========================
```

Build-only evidence: the compile and size numbers above are the entirety of
the hardware claim. Nothing was flashed, uploaded or monitored; the board
revision of the owner's unit remains unverified against M5Stack documentation
(see `docs/intake/2026-11-27-cardputer-board-revision.md`).

## 7. Passive-scan-only guarantee

The only scan mode configured is passive. Quoted from
`firmware/src/main.cpp`:

```cpp
  gScan->setActiveScan(false);  // passive: no scan request is ever transmitted
```

No Wi-Fi, cloud, Tesla API, GATT, writes, bonding or enrolment exist anywhere in
`firmware/`. The sleep/awake decode is pure C++ in `core/`. A static fitness
function in the repo rejects connection/client call sites under `firmware/`,
`apps/`, `core/` and `tools/`.

## 8. Deploy targets — owner-gated (two layers)

**Do not run this in agent sessions.** Flashing is a physical, owner-owned
action. The gate has two layers because an in-repo variable alone is only
advisory — an agent shares the owner's shell and could set it:

1. **Script gate** — the deploy target refuses (exit 2) unless
   `TPMS_ALLOW_FLASH=1` is set, and the refusal message says exactly which
   variable to set and how to rerun.
2. **Harness permission** — `opencode.jsonc` marks shell commands matching
   `*deploy*`, `*upload*`, `pio *` and `esptool*` as `ask`: an OpenCode agent
   session is prompted for a human decision before running them, and
   non-interactive sessions reject the command instead. This layer is
   best-effort command-text matching, not a security boundary (indirect or
   obfuscated commands can bypass it); the script gate above stays primary.

The canonical deploy contract is one command:

```sh
# inside the repository; arguments pass through to the PlatformIO target
.agentic-template/bin/project deploy cardputer
.agentic-template/bin/project deploy cardputer-ui --port /dev/ttyACM0
.agentic-template/bin/project deploy cardputer-diag --monitor
```

`nix run .#deploy` is a convenience wrapper that routes through the same
contract (it executes `project deploy "$@"`); it is not a second path.

With the owner's variable set, what runs: a build of the selected PlatformIO
environment, then `pio run -e <env> -t upload`, and with `--monitor` the
115200 serial monitor afterwards.

Available environments (`firmware/platformio.ini`):

| Environment | Surface |
|---|---|
| `cardputer` | passive-only default (no display, no keyboard, no diagnostics) |
| `cardputer-ui` | + display, keyboard, dashboard |
| `cardputer-diag` | + diagnostic allowlist surface (live use remains approval-gated) |

Safety reminders (see HANDOFF.toon risks and the design.md hardware checklist):

- **First flash is STATIONARY ONLY** — parked, or a spare sensor off the wheel;
  never while driving.
- The owner's exact board revision is unverified
  (`unknowns.cardputer_unit_revision`); confirm the board marking before the
  first flash.

Equivalent direct PlatformIO invocation, for the owner only, after approval:

```sh
cd firmware
"$PIO" run -e cardputer -t upload    # REQUIRES OWNER APPROVAL — FLASHING GATED
"$PIO" device monitor -b 115200      # REQUIRES OWNER APPROVAL — serial port
```

Expected serial output at 115200 baud:

```text
tpms-passive: build-only slice, flashing gated, board revision unverified
tpms-passive: scanning (passive mode; no scan requests transmitted)
slot=0 state=fresh age=1234ms pressure=290.0kPa temperature=22.0C battery=3.050V source=advertisement rssi=-62
slot=0 activity adverts=120 sleep=118 awake=2 rejected=0 first_seen=0ms ago last_seen=1ms ago awake_window=3s
```

Slot indices 0–3 are assigned in order of first sighting as a placeholder;
manual wheel assignment ships with the UI, which is gated by the UI gate.
