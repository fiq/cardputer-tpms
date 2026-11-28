# TPMS-004 design — bounded registry, identity persistence, sightings, diag reconcile

Adapted from the MicroPython sibling (read-only review 2026-11-28:
`docs/adr/0003-chk-locked-rows.md`, `docs/adr/0004-wake-and-read.md`,
`app/state.py`, `app/sightings.py`, `app/gatt.py`,
`tools/scrub_sightings.py`) to the existing C++ journey IA. Facts from
the sibling are separated from inference below.

## 1. Facts from the sibling (observed, read-only)

- Registry bound is 32; the longest-unheard UNLABELLED sensor is
  forgotten when full; labelled sensors are never dropped
  (`state.py::_forget_one`).
- Identity is the string `"<type>/<MAC>"` — address type and MAC
  together (`gatt.py::parse_address`); type is 0 (public) or 1 (random).
- Assignments persist as wheel→address JSON, filtered on load, with any
  OSError/ValueError yielding `{}` (`main.py::load_assignments`); saved
  only when the UI requests it (no churn).
- Sightings: MAX_DEVICES 40, NORMAL_EVENTS 6, PINNED_EVENTS 64,
  RSSI_DELTA 8 dB, HEARTBEAT_MS 30000; first event kept, oldest
  interior dropped; unpinned least-recently-seen evicted; snapshots to
  flash every 30 s; `rebase()` shifts stored times after reload
  (`sightings.py`).
- ADR-0004: the VCSEC request framing is NOT public; the reference
  project (anufryieu/tesla-tpms-ble, MIT) tries 8 fixed framings of one
  PT read; `TPDataRequest.NEW_SENSOR_INFO` (35=2) reply is the sensor
  public key used for enrolment and carries no battery value.
- ADR-0002 allowlist: only genealogy (31=3), reset stats (36=1), notify
  stats (37=1) and PT read (35=1) are encodable; NEW_SENSOR_INFO is
  excluded. ADR-0004 narrows the offered menu to the PT read only.
- Scrub: addresses are the sensitive field; remap deterministically by
  first-seen order to locally-administered synthetic MACs
  (`02:00:00:xx:xx:xx`-style), keep telemetry, optionally keep only
  pinned devices.

## 2. Inference and adaptation decisions (ours)

### D1 — Identity: 6 raw bytes + type, opaque

`SensorIdentity { uint8_t addr[6]; uint8_t type; }` — verbatim NimBLE
`getVal()` bytes plus `getType()`. No canonicalisation, no endian games:
the same producer (NimBLE) compares equal across sessions. Same MAC
with a different type is a different sensor (sibling fact, BLE
semantics). Display formats hex big-endian (human convention) but never
participates in identity.

### D2 — Registry: 32 rows, stable pseudonyms, deterministic eviction

- Rows are assigned in first-sighting order; `S<index>` pseudonyms stay
  until the row is evicted or operator-released (stability: counters
  survive neighbours' churn).
- Eviction when full: the longest-unheard UNBOUND row (tie → higher
  index, so RG7 keeps the lower). Bound rows are never evicted (RG4).
- When every row is bound and full, the frame is counted `untracked`
  (per frame, never a sensor identity) — same honesty rule as before.
- `choose_displacement_slot` (2-minute quiet eviction) is DELETED: the
  bound makes starvation structurally impossible; the operator `release`
  flow is kept for manual tidying.
- Smoothed RSSI (EMA ⅓ new + ⅔ old, sibling `rssi_avg`) is kept per row
  for the strongest-nearby marker and display bars only — never for
  identity or eviction order.

### D3 — Assignment persistence: versioned CRC record, injectable adapter

- `AssignmentStore::encode` → `{magic "TPAS", u8 version=1, u8 count,
  entries{u8 wheel, u8 type, u8 mac[6]}, crc32}`; `decode` validates
  everything and drops invalid entries (PS3/PS4: any corruption ⇒ no
  bindings, never a crash, never partial trust).
- `StorageAdapter` = {read(buf,cap,len*), write(buf,len)}; host tests
  use an in-memory fake; firmware uses an ESP-IDF `Preferences` blob
  (`tpms` namespace, key `assign`). NVS handles wear-leveling; we write
  only on committed change (PS5/PS6) so idle traffic never touches flash.
- Bindings whose sensor is not currently heard remain in the
  assignment model (dangling is legal; the sensor resolves when heard —
  PS2). This mirrors the sibling's `assignments` surviving reboots
  independently of live sightings.

### D4 — Sightings: two tiers, pinning, replay format, redaction

- Port of the sibling's semantics with C++ bounds: MAX_DEVICES 40,
  NORMAL 6 / PINNED 64 events, RSSI_DELTA 8 dB, HEARTBEAT 30 s. Event =
  {t_ms, rssi, awake, mv/psi/°C flags+values, source, raw bytes, len}.
- Device summary: first/last, count, best/worst/last RSSI, min/max
  battery, awake. Provenance = the frame `Source` (advertisement /
  replay / diagnostic) per event.
- Pinned = wheel-bound identities (set from the assignment model);
  pinned rows never evicted and keep 64 events.
- Firmware snapshots to flash every 30 s ONLY when dirty; `rebase()`
  shifts times after reload so ages stay sane across the device-clock
  restart (sibling fact, adapted: shift by newest last-seen).
- Export: JSONL (one device per line: identity, summary, events with
  raw hex). `scrub`: deterministic remap to `02:00:00:00:NN:NN` by
  first-seen order (index-based), telemetry preserved, optional
  pinned-only. The device dashboard NEVER prints addresses at all
  (pseudonyms only) — stricter than the sibling's phone page.
- The Tee principle: the log is fed after the registry fold and is
  best-effort; a sightings fault must never stall the scan path
  (firmware wraps the call; core API is pure).

### D5 — Diagnostic allowlist: fail closed

- `DiagRequest` keeps the protocol-defined values DOCUMENTED, but
  `encode_tpdata_request` now refuses anything except
  `pressure_temperature` (DG1); `diag_request_allowed()` is the single
  predicate (DG2); `begin_request` refuses non-allowlisted values even
  if enabled (DG3).
- `kRefPtFramings`: the 8 reference PT framings (from the sibling's
  `REF_PT_FRAMES`, ultimately anufryieu/tesla-tpms-ble) are recorded as
  GUIDANCE CONSTANTS with provenance in the header — never
  concatenated, never transmitted. The transport remains fail-closed
  and physically unverified; ADR-0004's live-read flow is explicitly
  NOT implemented.
- genealogy/reset/notify requests from the sibling's wider allowlist
  are NOT added here: nobody has shown them non-mutating, and our slice
  keeps exactly one allowlisted read.

### D6 — DISCOVER: stable list, browsing, BIG view

- Rows keep first-sighting order (stability, D1 principle "never
  signal-sorted"); the sibling's strongest-first list ordering is
  deliberately NOT taken (ADR-0003's own complaint: rows reshuffle with
  signal swings) — instead a `*` marks the strongest nearby sensor
  (smoothed RSSI, 15 s window) while order stays stable.
- Five visible rows (screen bound), `N MORE` count, cursor scrolls the
  whole registry (UI1/UI2). `>` cursor marker.
- The wheel word appears ONLY on rows the operator explicitly bound;
  unbound rows never carry one (UI3) — this relaxes TPMS-003's D1
  "no wheel word on DISCOVER" precisely because the registry now lists
  bound sensors too; hiding an operator-made fact would be the
  dishonest option. Recorded as a persona decision below.
- Enter: unbound row → ASSIGN (unchanged two-enter confirm); bound row
  → BIG focused view (the existing honest single-sensor view,
  generalised) — reachable also from COMPARE and console `detail`.
- `r` release: staged+confirmed, unbound rows only, now frees a
  registry row (UI7). Undo unchanged.

### D7 — Firmware wiring

- The 4-slot table becomes `SensorRegistry`; identity from
  `NimBLEAddress`; pending ring (BLE task) unchanged.
- On boot: load assignments (corruption-safe), seed the registry
  lazily (dangling bindings legal), load + rebase sightings, pin
  sightings to bound identities.
- Console: `sensors` lists registry rows (bound word, ages, RSSI),
  `candidates` unchanged semantics over registry, `release` frees an
  unbound registry row, `sightings export` prints the JSONL (for
  owner capture), diag commands unchanged.
- Dashboard: slots array → registry rows with pseudonyms + wheel +
  ages + counters; new `sightings` summary object (counts, per-device
  summaries with pseudonyms, NO addresses); `untracked_frames`
  retained.

## 3. Persona positions on the contested choices

```
choice: list bound sensors on DISCOVER with their wheel word
  architect     accepts     (it is an operator-made fact, not inference)
  tech-lead     encourages  (hides nothing; registry includes bound rows)
  product-owner encourages (walk-around view shows what is already set)
choice: keep first-sighting row order (not strongest-first)
  architect     encourages  (stability is a stated ADR-0003 complaint)
  tech-lead     accepts     (strongest marker gives the comparison affordance)
  product-owner accepts     (marker + bars suffice for walk-around use)
choice: persist assignments to NVS blob via adapter
  architect     encourages  (versioned + CRC + injectable, reversible)
  tech-lead     accepts     (compile-verified only; owner-gated before flash)
  product-owner encourages (reboot no longer loses the session's work)
```

## 4. Testing strategy

- Test-first for every scenario above; host suite grows to cover RG/PS/
  SL/DG/UI families plus acceptance composites (late sensor into a
  full registry; bound preservation among many; reboot restore; corrupt
  storage boot; identity types distinct across persistence; replay
  reconstructs registry state; redacted export contains no original
  address; no forbidden request bytes can exist).
- Automated mutation driver `tools/mutate.py`: targeted, line-anchored
  source mutations over the new core modules, each asserted to turn a
  designated test red, then restored and re-run green. Results appended
  to `tests/host/MUTATION_LOG.md`. No prose-only claims.
- Firmware: three PlatformIO environments (default passive-only,
  cardputer-ui, cardputer-diag) must compile with
  `PLATFORMIO_CORE_DIR=/tmp/opencode/pio-core`; passive-only static
  fitness check must stay green (no connect tokens, setActiveScan(false)
  positive check).

## 5. Deliberately not built

GATT transmission of any request (including the PT read), wake/LF,
the sibling's crash-guard/watchdog and web/Wi-Fi stack, trend
analytics, battery percentage, a Markdown spec export. Conditions to
revisit: a proven offline protocol implementation plus explicit owner
approval for live diagnostics (unchanged gate).

## 6. Independent plan review resolutions (2026-11-28, NeuralWatt Flex)

FIX-THEN-SHIP verdict; all HIGH/MEDIUM findings resolved in the change
artifact before implementation:

1. TPMS-003 reconciliation is now explicit: MODIFIED delta RC1-RC4
   (D1 narrowing to UI3, K2 narrowing to UI4/UI5, W10-W13 +
   choose_displacement_slot REMOVED, K13/K14 re-targeted), task T9
   rewrites/retires the affected TPMS-003 tests, HANDOFF records the
   assertion changes.
2. Redaction is sound: the redacted export drops address fields AND
   raw event bytes (sensor identifiers are embedded in raw payloads);
   telemetry is preserved; mapping stays deterministic by first-seen
   order (SL8/A6).
3. Flash churn is bounded: snapshots at most every 300 s AND
   dirty-gated; persisted payload = pinned events + all summaries,
   unpinned raw event bytes stay RAM/console-only; payload under
   6 KiB (SL9/SL10). Rebase uses wrap-safe arithmetic and renders
   session-relative ages (SL11).
4. Acceptance map uses dedicated composite scenarios A1-A8 (no
   duplicate keys).
5. Stability mechanism: rows are a fixed array; evicted rows free
   their index; the lowest free index is filled next; "first-sighting
   order" therefore degrades to index order after reuse (documented).
6. Eviction tie-break: equally-unheard ties evict the HIGHEST index
   (deliberate deviation from the sibling's min() lower-eviction).
7. Replay guarantee narrowed: identities, summaries and latest decoded
   values restore with provenance=replay; ring counts restore as
   exported (lossy by design going forward, lossless in transport).
8. Identity is on-air byte order verbatim; display hex never
   participates in identity; the address type is an opaque u8 on load
   (only the 6-byte MAC is validated); export↔import equality is
   tested.
9. Firmware wiring has a recorded owner-gated manual validation path
   (below).
10. Store decode edge cases: CRC32 covers version + count + entries;
    duplicate wheel entries resolve last-wins (the assignment model
    keeps one wheel per slot); duplicate identities across wheels
    drop the later one (first occurrence wins); count exceeding the
    record capacity rejects the whole record (defaults).

## 7. Owner-gated manual hardware validation checklist (recorded, not automatable here)

1. Flash requires explicit owner approval (unchanged gate).
2. After flash: console `sensors` lists registry rows; `assign`/`confirm`,
   power-cycle, verify bindings restored by identity (`wheels`).
3. Corrupt the storage blob (owner-chosen method), power-cycle, verify
   defaults and normal function (A3 on device).
4. `sightings export` prints JSONL; verify pinned wheels appear with
   events; verify a later boot rebases ages (SL11 on device).
5. Verify NVS write count stays proportional to assignment changes and
   5-minute dirty snapshots (SL9 on device).

## 8. Final independent review resolutions (2026-11-28, NeuralWatt Flex)

Verdict FIX-THEN-SHIP. Resolved before handoff:

- **BLOCKER fixed**: `persist_decode` no longer allocates `Device[40]`
  (~145 KB) on the stack; it validates + CRCs first, then decodes
  device-by-device directly into the member array (8 KB loopTask safe).
- **HIGH fixed**: the firmware's 8 KiB sightings buffers are static/file
  scope, never on the loop stack.
- **HIGH recorded for the owner gate**: `gSightings` is 145.5 KB of .bss
  (firmware map) on a no-PSRAM ESP32-S3; re-measure free heap before the
  first flash and shrink `kSightingsPinnedEvents` / `kSightingsMaxDevices`
  if starved (the bounds are constants, one-line change). A deterministic
  host guard (`-Wframe-larger-than` on the core target) fails the build if
  any core function grows a large automatic object again; the firmware
  buffers are static/file scope and the decode path parses per device.
- MEDIUM fixed: binding saves compare wheel-keyed sets (no spurious NVS
  write while a bound sensor is absent at boot).
- LOW fixed: eviction/strongest time comparisons are signed-diff
  (rollover-safe); persist size bound uses `kWheelCount`; dead variable
  removed. Persist quantisation (pressure 0.01 bar, temperature 1 degC) is
  documented as a snapshot-only lossiness; the JSONL replay path is exact.
