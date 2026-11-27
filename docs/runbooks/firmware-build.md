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

## 8. Monitor — REQUIRES OWNER APPROVAL — FLASHING GATED

**Do not run this in agent sessions.** Flashing and serial-port access require
explicit owner approval. There is intentionally no upload command in this
runbook.

For the owner, after approval only:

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
