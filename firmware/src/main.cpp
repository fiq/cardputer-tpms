// TPMS passive BLE adapter — M5Stack Cardputer (ESP32-S3).
//
// BUILD-ONLY SLICE: this firmware is cross-compiled and sized, never flashed
// here. Flashing requires explicit owner approval.
// BOARD REVISION UNVERIFIED: the exact internal board revision (Cardputer ADV
// vs Stamp-S3A) is not confirmed against M5Stack documentation; see
// docs/intake/2026-11-27-cardputer-board-revision.md.
//
// PASSIVE SCAN ONLY (default build). The radio listens to advertisements and
// never transmits a scan request: the scan is configured with setActiveScan(false).
// No Wi-Fi, no GATT and no display exist in the default binary; the TPMS-002
// surfaces (dashboard, display, manual diagnostic session) compile only in the
// opt-in PlatformIO environments and are additionally inert by construction
// (the diagnostic radio step is not implemented and fails closed).
//
// TPMS-003 UX (journey IA): DISCOVER candidates -> ASSIGN a wheel explicitly
// (stage + confirm + undo) -> WHEEL focused voltage -> COMPARE four wheels ->
// DIAG honest status. The Cardputer keyboard is the primary control (opt-in
// UI build, official M5Cardputer SDK; PHYSICALLY UNVERIFIED) and the USB
// serial console is the secondary path with identical semantics through the
// same host-tested controller. Wheel assignments are RAM/SESSION-ONLY: a
// reboot clears them (no persistence exists — never claim otherwise).
// Signal strength is a candidate hint only — it is never used to infer a
// wheel position, and an unbound slot is only displaced when it has been
// quiet for two minutes (wheel-bound slots are never displaced; extra
// sensors beyond four are counted, never merged). Unassigned wheels in
// COMPARE are empty outlines: a candidate sensor never borrows a wheel.
//
// The only radio behaviour here: every advertisement is decoded by the frozen
// core API, folded into at most four sensor slots and rendered as one honest
// serial line per event, plus an activity line every 30 s. Nothing is inferred
// beyond the decoded frame.

#include <Arduino.h>
#include <LittleFS.h>
#include <NimBLEDevice.h>
#include <Preferences.h>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "tpms/assignment_store.h"
#include "tpms/diag_session.h"
#include "tpms/display.h"
#include "tpms/registry.h"
#include "tpms/sightings.h"
#include "tpms/protocol.h"
#include "tpms/report.h"
#include "tpms/state.h"
#include "tpms/ui_controller.h"
#include "tpms/wheels.h"

#if TPMS_ENABLE_DASHBOARD
#include "dashboard.h"
#endif
#if TPMS_ENABLE_DISPLAY
#include "keyboard_input.h"
#include "ui_display.h"
#endif
#if TPMS_ENABLE_DIAG
#include "diag_transport.h"
#endif

namespace {

// TPMS-004: a bounded 32-sensor registry separate from the four wheel
// bindings. Registry rows are stable first-sighting pseudonyms keyed by
// identity (address bytes AND address type); a wheel binding addresses a
// registry INDEX. Assigned sensors are never evicted; when full, the
// longest-unheard unbound sensor is evicted deterministically. Signal
// strength is never identity.
constexpr uint8_t kMaxSlots = tpms::kRegistryMax;

// Activity/counter summary cadence.
constexpr uint32_t kActivityPeriodMs = 30000UL;

// Display refresh cadence: compose + diff-paint twice a second.
constexpr uint32_t kDisplayPeriodMs = 500UL;

// Passive scan timing (NimBLE-Arduino 1.4.x takes milliseconds). A 99 ms
// window in a 100 ms interval listens almost continuously and, with active
// scanning disabled, transmits nothing.
constexpr uint16_t kScanIntervalMs = 100;
constexpr uint16_t kScanWindowMs = 99;

// Each start() burst blocks for this many seconds while callbacks receive
// advertisements; loop() then re-checks the activity ticker and restarts.
constexpr uint32_t kScanBurstSeconds = 5;

// Restart guard if the controller ever stops scanning.
constexpr uint32_t kScanRestartGuardMs = 5000UL;

constexpr size_t kLineCap = 192;
constexpr uint8_t kNoSlotIdx = 0xFF;

tpms::SlotConfig gSlotConfig{};  // fresh window defaults to 10 minutes

tpms::UiController gUi;  // owns the wheel assignment (bindings = registry indices)

tpms::SensorRegistry gRegistry(gSlotConfig);
tpms::Sightings gSightings;

// Persisted bindings last written: wheels that do not resolve this session
// keep their stored identity, so a save never silently forgets a wheel
// whose sensor is currently absent.
tpms::WheelBinding gSavedBindings[tpms::kMaxBindings] = {};
uint8_t gSavedCount = 0;

// Rows shared by every surface: occupied registry rows in index order.
const tpms::SensorSlot* gRows[tpms::kRegistryMax] = {};
uint8_t gRowIndices[tpms::kRegistryMax] = {};
uint8_t gRowCount = 0;

void buildRows() {
  gRowCount = gRegistry.occupied_indices(gRowIndices, tpms::kRegistryMax);
  for (uint8_t i = 0; i < gRowCount; ++i) {
    gRows[i] = gRegistry.slot(gRowIndices[i]);
  }
  gUi.set_row_map(gRowIndices, gRowCount);
}

// Registry eviction protection: a row is protected while its identity is
// wheel-bound. Installed ALWAYS (the registry fails closed without it).
bool registry_row_bound(void* ctx, uint8_t index) {
  (void)ctx;
  return gUi.wheels().slot_assigned(index);
}

// --- persistence adapters (injectable in core; real ones on device) ---
class NvsAssignmentStorage : public tpms::StorageAdapter {
 public:
  bool read(uint8_t* buf, size_t cap, size_t* len_out) override {
    Preferences prefs;
    if (!prefs.begin("tpms", true)) {
      return false;
    }
    size_t len = prefs.getBytesLength("assign");
    if (len == 0 || len > cap) {
      prefs.end();
      return false;
    }
    len = prefs.getBytes("assign", buf, cap);
    prefs.end();
    *len_out = len;
    return len > 0;
  }
  bool write(const uint8_t* buf, size_t len) override {
    Preferences prefs;
    if (!prefs.begin("tpms", false)) {
      return false;
    }
    const size_t written = prefs.putBytes("assign", buf, len);
    prefs.end();
    return written == len;
  }
};

class FsSightingsStorage  // LittleFS file: the snapshot blob (CRC'd anyway)
{
 public:
  bool read(uint8_t* buf, size_t cap, size_t* len_out) {
    File file = LittleFS.open("/tpms_sightings.bin", "r");
    if (!file) {
      return false;
    }
    const size_t len = file.size();
    if (len == 0 || len > cap) {
      file.close();
      return false;
    }
    const size_t got = file.read(buf, len);
    file.close();
    *len_out = got;
    return got == len;
  }
  bool write(const uint8_t* buf, size_t len) {
    File file = LittleFS.open("/tpms_sightings.bin", "w");
    if (!file) {
      return false;
    }
    const size_t wrote = file.write(buf, len);
    file.close();
    return wrote == len;
  }
};

NvsAssignmentStorage gAssignmentStorage;
FsSightingsStorage gSightingsStorage;
bool gStorageOk = false;  // LittleFS mounted read-write without formatting

// Save ONLY when the committed binding set changes (no flash churn).
void maybeSaveBindings() {
  tpms::WheelBinding current[tpms::kMaxBindings];
  uint8_t count = 0;
  const tpms::Wheel order[tpms::kWheelCount] = {
      tpms::Wheel::front_left, tpms::Wheel::front_right,
      tpms::Wheel::rear_left, tpms::Wheel::rear_right};
  for (tpms::Wheel wheel : order) {
    const uint8_t index = gUi.wheels().slot_of(wheel);
    if (index == tpms::kNoSlot || !gRegistry.occupied(index)) {
      continue;
    }
    current[count].wheel = wheel;
    current[count].identity = gRegistry.identity(index);
    ++count;
  }
  // Keep stored identities for wheels that did not resolve this session.
  for (uint8_t i = 0; i < gSavedCount; ++i) {
    bool present = false;
    for (uint8_t j = 0; j < count; ++j) {
      present = present || current[j].wheel == gSavedBindings[i].wheel;
    }
    if (!present && count < tpms::kMaxBindings) {
      current[count++] = gSavedBindings[i];
    }
  }
  bool changed = count != gSavedCount;
  for (uint8_t i = 0; i < count && !changed; ++i) {
    bool found = false;
    for (uint8_t j = 0; j < gSavedCount && !found; ++j) {
      found = current[i].wheel == gSavedBindings[j].wheel &&
              tpms::identity_equal(current[i].identity,
                                   gSavedBindings[j].identity);
    }
    changed = !found;  // wheel-keyed set comparison
  }
  if (!changed) {
    return;
  }
  if (tpms::save_assignments(gAssignmentStorage, current, count)) {
    for (uint8_t i = 0; i < count; ++i) {
      gSavedBindings[i] = current[i];
    }
    gSavedCount = count;
  }
  // Re-protect the assigned sensors in the sightings log.
  tpms::SensorIdentity pinned[tpms::kMaxBindings];
  uint8_t pinned_count = 0;
  for (uint8_t i = 0; i < count; ++i) {
    pinned[pinned_count++] = current[i].identity;
  }
  gSightings.set_pinned(pinned, pinned_count);
}

// Journey IA controller: driven by the keyboard (primary) and the serial
// console (secondary) with identical semantics (declared above).

NimBLEScan* gScan = nullptr;
uint32_t gLastActivityMs = 0;
uint32_t gLastScanStartMs = 0;
uint32_t gLastDisplayMs = 0;

// A newly heard sensor waits in this bounded ring until the loop task
// folds it into the slot table. The NimBLE callback (BLE task) only
// decodes and enqueues; every mutation of the slot table, the controller
// and the serial console happens on the loop task, so there is no
// cross-task race on shared state. Overflow drops the frame and counts
// it honestly.
struct PendingFrame {
  NimBLEAddress address;
  tpms::Reading reading;
};
PendingFrame gPending[8];
volatile size_t gPendingHead = 0;
volatile size_t gPendingTail = 0;
portMUX_TYPE gPendingMux = portMUX_INITIALIZER_UNLOCKED;

// Sensors seen beyond the four trackable slots (supervisor blocker fix):
// this counts REJECTED FRAMES (one per frame the table could not accept),
// not unique sensors — an untracked frame never becomes an identity.
// Written only on the loop task; read by console/JSON on the same task.
uint32_t gUntrackedFrames = 0;

// Frames dropped because the pending ring was full. Written on the BLE
// task under gPendingMux; read on the loop task through dropped_frames()
// which takes the same mux (no torn cross-task read).
volatile uint32_t gDroppedFrames = 0;

uint32_t dropped_frames() {
  portENTER_CRITICAL(&gPendingMux);
  const uint32_t value = gDroppedFrames;
  portEXIT_CRITICAL(&gPendingMux);
  return value;
}

// An unbound slot must be quiet for at least this long before a newly
// heard sensor may displace it (wheel-bound slots are never displaced).
constexpr uint32_t kCandidateQuietMs = 120000UL;  // 2 minutes

// Scan-complete callback for the NON-BLOCKING start() overload (installed
// NimBLE 1.4.x header, NimBLEScan.h line 65): start(duration, callback,
// is_continue) returns immediately; the scan runs asynchronously and
// calls back on completion. The loop stays responsive for the keyboard,
// console and dashboard while walking beside the car.
volatile bool gScanComplete = false;
void onScanComplete(NimBLEScanResults) { gScanComplete = true; }

void printLine(const char* buf) {
  Serial.println(buf);
}

void printRow(uint8_t registry_index, uint32_t now_ms) {
  const tpms::SensorSlot* slot = gRegistry.slot(registry_index);
  if (slot == nullptr) {
    return;
  }
  char buf[kLineCap];
  tpms::format_slot_line(*slot, now_ms, buf, sizeof(buf));
  printLine(buf);
}

// Fold one decoded frame into the registry (LOOP TASK ONLY). Identity is
// address bytes AND address type. Assigned sensors are protected from
// eviction; a full registry evicts the longest-unheard unbound row.
// Frames the registry cannot accept are counted per frame (never as an
// identity). Stored bindings resolve here when their sensor is re-heard.
void foldFrame(const NimBLEAddress& address, const tpms::Reading& reading) {
  tpms::SensorIdentity identity{};
  const uint8_t* raw = address.getNative();  // 6 bytes, on-air order
  std::memcpy(identity.addr, raw, 6);
  identity.type = address.getType();
  const uint32_t now_ms = millis();
  const uint8_t index = gRegistry.observe(identity, reading, now_ms);
  if (index == tpms::kNoRegistryIndex) {
    ++gUntrackedFrames;
    return;
  }
  gSightings.observe(identity, reading, now_ms);
  for (uint8_t i = 0; i < gSavedCount; ++i) {
    if (tpms::identity_equal(gSavedBindings[i].identity, identity) &&
        gUi.wheels().slot_of(gSavedBindings[i].wheel) == tpms::kNoSlot &&
        !gUi.wheels().slot_assigned(index)) {
      if (gUi.apply_stored_binding(gSavedBindings[i].wheel, index)) {
        maybeSaveBindings();
      }
    }
  }
  buildRows();
  printRow(index, now_ms);
}

// Drain the pending ring (LOOP TASK ONLY).
void drainPending() {
  for (;;) {
    PendingFrame frame;
    portENTER_CRITICAL(&gPendingMux);
    const bool empty = gPendingHead == gPendingTail;
    if (!empty) {
      frame = gPending[gPendingHead];
      gPendingHead = (gPendingHead + 1) % (sizeof(gPending) / sizeof(gPending[0]));
    }
    portEXIT_CRITICAL(&gPendingMux);
    if (empty) {
      return;
    }
    foldFrame(frame.address, frame.reading);
  }
}

class PassiveScanCallbacks : public NimBLEAdvertisedDeviceCallbacks {
 public:
  // BLE TASK: decode and enqueue only. No slot mutation, no serial IO.
  void onResult(NimBLEAdvertisedDevice* device) override {
    const uint32_t now_ms = millis();
    const uint8_t* data = device->getPayload();
    const size_t len = device->getPayloadLength();

    const tpms::Reading reading = tpms::decode_advertisement(
        data, len, tpms::kDefaultProfile, tpms::Source::advertisement,
        static_cast<int16_t>(device->getRSSI()), now_ms);

    // Company id alone is not identity: only frames the decoder accepts
    // as a TPMS shape get a slot. Vehicle/key adverts are dropped.
    if (reading.outcome == tpms::Outcome::not_tesla) {
      return;
    }

    portENTER_CRITICAL(&gPendingMux);
    const size_t next = (gPendingTail + 1) % (sizeof(gPending) / sizeof(gPending[0]));
    if (next == gPendingHead) {
      ++gDroppedFrames;  // ring full: honest counter, no blocking
      portEXIT_CRITICAL(&gPendingMux);
      return;
    }
    gPending[gPendingTail] = {device->getAddress(), reading};
    gPendingTail = next;
    portEXIT_CRITICAL(&gPendingMux);
  }
};

PassiveScanCallbacks gCallbacks;

#if TPMS_ENABLE_DIAG
// Bounded manual diagnostic session (TPMS-002). Disabled by default; the
// only way to enable it is the serial console command below — a physical
// operator action at the device, never a network or web action. The radio
// step is NOT implemented (see diag_transport.h): an armed request is
// reported honestly and simply times out inside the session bounds.
tpms::DiagSession gDiagSession{tpms::DiagSessionConfig{}};
#endif  // TPMS_ENABLE_DIAG

// ---------------------------------------------------------------------------
// Operator console (device-local, USB serial) — the SECONDARY control
// surface, with semantics identical to the keyboard (same controller).
// ---------------------------------------------------------------------------

void printHelp() {
  printLine("commands: help slots wheels candidates");
  printLine("  assign <FL|FR|RL|RR> <slot>   stage a wheel binding");
  printLine("  release <slot>                 stage freeing an unbound slot");
  printLine("  wheels clear                   stage clearing all bindings");
  printLine("  confirm | cancel | undo        apply / drop / revert staged");
  printLine("  detail <slot> | detail off     wheel view (display)");
#if TPMS_ENABLE_DIAG
  printLine("  diag on | diag off | diag status");
#endif
}

void printSlots() {
  char buf[kLineCap];
  const uint32_t now_ms = millis();
  for (uint8_t p = 0; p < gRowCount; ++p) {
    const uint8_t index = gRowIndices[p];
    const tpms::SensorSlot* slot = gRegistry.slot(index);
    if (slot == nullptr) {
      continue;
    }
    const tpms::SensorSlot::Status st = slot->status(now_ms);
    const tpms::Wheel wheel = gUi.wheels().wheel_of(index);
    std::snprintf(buf, sizeof(buf),
                  "pos=%u S%u wheel=%s rssi=%ddBm measured=%lums ago "
                  "packet=%lums ago",
                  static_cast<unsigned>(p), static_cast<unsigned>(index),
                  tpms::wheel_name(wheel),
                  static_cast<int>(st.last.frame.rssi_dbm),
                  static_cast<unsigned long>(
                      st.has_measurement ? st.measurement_age_ms : 0),
                  static_cast<unsigned long>(st.heard_age_ms));
    printLine(buf);
  }
  if (gRowCount == 0) {
    printLine("no sensors seen yet");
  }
  char extra[kLineCap];
  std::snprintf(extra, sizeof(extra),
                "registry: %u/%u rows, %lu untracked frames (beyond registry), "
                "%lu dropped",
                static_cast<unsigned>(gRowCount),
                static_cast<unsigned>(kMaxSlots),
                static_cast<unsigned long>(gUntrackedFrames),
                static_cast<unsigned long>(dropped_frames()));
  printLine(extra);
}

void printWheels() {
  const tpms::Wheel order[tpms::kWheelCount] = {
      tpms::Wheel::front_left, tpms::Wheel::front_right,
      tpms::Wheel::rear_left, tpms::Wheel::rear_right};
  char buf[kLineCap];
  for (tpms::Wheel wheel : order) {
    const uint8_t index = gUi.wheels().slot_of(wheel);
    if (index == tpms::kNoSlot) {
      std::snprintf(buf, sizeof(buf), "wheel=%s row=unassigned",
                    tpms::wheel_name(wheel));
    } else {
      std::snprintf(buf, sizeof(buf), "wheel=%s row=S%u (%u)",
                    tpms::wheel_name(wheel), static_cast<unsigned>(index),
                    static_cast<unsigned>(index));
    }
    printLine(buf);
  }
  if (gUi.wheels().has_pending()) {
    if (gUi.wheels().pending_is_clear()) {
      printLine("pending: clear all wheels (confirm or cancel)");
    } else {
      std::snprintf(buf, sizeof(buf),
                    "pending: %s = pos %u (confirm or cancel)",
                    tpms::wheel_name(gUi.wheels().pending_wheel()),
                    static_cast<unsigned>(gUi.wheels().pending_slot()));
      printLine(buf);
    }
  } else {
    printLine("no pending change (type confirm after assign)");
  }
}

// Candidate listing: unbound registry rows, strongest smoothed signal
// first. Signal is a hint for a human decision, never an identity proof.
void printCandidates() {
  uint8_t candidates[tpms::kRegistryMax];
  uint8_t count = 0;
  const uint32_t now_ms = millis();
  for (uint8_t p = 0; p < gRowCount; ++p) {
    if (!gUi.wheels().slot_assigned(gRowIndices[p])) {
      candidates[count++] = gRowIndices[p];
    }
  }
  if (count == 0) {
    printLine("no unassigned candidates");
    return;
  }
  for (uint8_t i = 0; i < count; ++i) {
    for (uint8_t j = static_cast<uint8_t>(i + 1); j < count; ++j) {
      if (gRegistry.smoothed_rssi(candidates[j]) >
          gRegistry.smoothed_rssi(candidates[i])) {
        const uint8_t tmp = candidates[i];
        candidates[i] = candidates[j];
        candidates[j] = tmp;
      }
    }
  }
  char buf[kLineCap];
  for (uint8_t i = 0; i < count; ++i) {
    std::snprintf(buf, sizeof(buf),
                  "candidate S%u sig=%ddBm (strongest signal is a hint, "
                  "not identity)",
                  static_cast<unsigned>(candidates[i]),
                  static_cast<int>(gRegistry.smoothed_rssi(candidates[i])));
    printLine(buf);
  }
  (void)now_ms;
}

void handleConsole(uint32_t now_ms) {
  static char line[48];
  static size_t len = 0;
  while (Serial.available() > 0) {
    const char c = static_cast<char>(Serial.read());
    if (c == '\r') {
      continue;
    }
    if (c != '\n' && len + 1 < sizeof(line)) {
      line[len++] = c;
      continue;
    }
    line[len] = '\0';
    len = 0;
    if (std::strcmp(line, "help") == 0) {
      printHelp();
    } else if (std::strcmp(line, "slots") == 0) {
      printSlots();
    } else if (std::strcmp(line, "wheels") == 0) {
      printWheels();
    } else if (std::strcmp(line, "candidates") == 0) {
      printCandidates();
    } else if (std::strcmp(line, "wheels clear") == 0) {
      if (gUi.console_stage_clear()) {
        printLine("staged: clear all wheels — type confirm or cancel");
      } else {
        printLine("nothing to clear");
      }
    } else if (std::strncmp(line, "assign ", 7) == 0) {
      char wheel_word[8];
      unsigned slot = 0;
      if (std::sscanf(line, "assign %7s %u", wheel_word, &slot) == 2) {
        const tpms::Wheel wheel = tpms::wheel_from_name(wheel_word);
        if (wheel == tpms::Wheel::unassigned) {
          printLine("unknown wheel (use FL, FR, RL or RR)");
        } else if (gUi.console_stage(wheel, static_cast<uint8_t>(slot),
                                     gRowCount)) {
          char buf[64];
          std::snprintf(buf, sizeof(buf),
                        "staged: %s = slot %u — type confirm or cancel",
                        tpms::wheel_name(wheel), slot);
          printLine(buf);
        } else {
          printLine("no such slot (see: slots)");
        }
      } else {
        printLine("usage: assign <FL|FR|RL|RR> <slot>");
      }
    } else if (std::strncmp(line, "release ", 8) == 0) {
      unsigned slot = 0;
      if (std::sscanf(line, "release %u", &slot) == 1) {
        if (slot >= gRowCount) {
          printLine("no sensor at that position (see: slots)");
        } else if (gUi.stage_release(static_cast<uint8_t>(slot),
                                     gRowCount)) {
          char buf[64];
          std::snprintf(buf, sizeof(buf),
                        "staged: release slot %u — type confirm or cancel",
                        slot);
          printLine(buf);
        } else {
          printLine("slot is wheel-bound (never released); see: wheels");
        }
      } else {
        printLine("usage: release <slot>");
      }
    } else if (std::strcmp(line, "confirm") == 0) {
      if (gUi.has_pending_release()) {
        gUi.console_confirm();
        printLine("release applied (the slot awaits a new sensor)");
      } else if (gUi.console_confirm()) {
        printLine("applied (undo reverts the last confirmed change)");
      } else {
        printLine("nothing staged");
      }
    } else if (std::strcmp(line, "cancel") == 0) {
      gUi.console_cancel();
      printLine("staged change dropped");
    } else if (std::strcmp(line, "undo") == 0) {
      if (gUi.console_undo()) {
        printLine("last confirmed change reverted");
      } else {
        printLine("nothing to undo");
      }
    } else if (std::strncmp(line, "detail ", 7) == 0) {
      if (std::strcmp(line, "detail off") == 0) {
        gUi.console_detail(tpms::kNoRegistryIndex, gRowCount);
        printLine("detail off (compare view)");
      } else {
        unsigned slot = 0;
        if (std::sscanf(line, "detail %u", &slot) == 1) {
          gUi.console_detail(static_cast<uint8_t>(slot), gRowCount);
          char buf[48];
          std::snprintf(buf, sizeof(buf), "wheel view: slot %u", slot);
          printLine(buf);
        } else {
          printLine("usage: detail <slot> | detail off");
        }
      }
    }
#if TPMS_ENABLE_DIAG
    else if (std::strcmp(line, "diag on") == 0) {
      gDiagSession.enable(now_ms);
      Serial.println("diag=enabled (bounded session; radio step not implemented)");
    } else if (std::strcmp(line, "diag off") == 0) {
      gDiagSession.disable();
      Serial.println("diag=disabled");
    } else if (std::strcmp(line, "diag status") == 0) {
      Serial.printf("diag state=%d requests=%u replies=%u armed_not_transmitted=%d\n",
                    static_cast<int>(gDiagSession.state()),
                    static_cast<unsigned>(gDiagSession.requests_used()),
                    static_cast<unsigned>(gDiagSession.replies_ok()),
                    tpms::diag_request_armed_not_transmitted() ? 1 : 0);
    }
#endif  // TPMS_ENABLE_DIAG
    else if (line[0] != '\0') {
      printLine("unknown command (type help)");
    }
  }
}

#if TPMS_ENABLE_DISPLAY
void renderDisplay(uint32_t now_ms) {
  // Keyboard first (edge-debounced): the primary control surface.
  tpms::UiKey key;
  if (tpms::keyboard_poll(&key, 1) > 0) {
    gUi.key(key, gRowCount);
    maybeSaveBindings();
  }

  if (static_cast<uint32_t>(now_ms - gLastDisplayMs) < kDisplayPeriodMs) {
    return;
  }
  gLastDisplayMs = now_ms;
  const uint8_t strongest_index = gRegistry.strongest_nearby(now_ms, 15000);
  const uint8_t strongest =
      strongest_index == tpms::kNoRegistryIndex
          ? tpms::kNoRegistryIndex
          : gUi.position_of_index(strongest_index);
  tpms::DrawList list;
  switch (gUi.mode()) {
    case tpms::UiMode::discover:
      tpms::compose_discover(gRows, gRowIndices, gRowCount, gUi.wheels(),
                             gUi.selected(), strongest, now_ms, &list);
      if (gUi.has_pending_release()) {
        tpms::add_release_banner(gUi.pending_release_index(), &list);
      }
      break;
    case tpms::UiMode::assign:
      tpms::compose_assign(gRows, gRowIndices, gRowCount, gUi.candidate(),
                           gUi.wheel_cursor(), now_ms, &list);
      if (gUi.wheels().has_pending()) {
        tpms::add_pending_banner(gUi.wheels(), &list);
      }
      break;
    case tpms::UiMode::wheel:
      if (gUi.wheel_slot() < gRowCount) {
        tpms::compose_wheel(gRows, gRowIndices, gRowCount, gUi.wheels(),
                            gUi.wheel_slot(), now_ms, &list);
      } else {
        tpms::compose_compare(gRows, gRowIndices, gRowCount, gUi.wheels(),
                              gUi.compare_cursor(), now_ms, &list);
      }
      break;
    case tpms::UiMode::diag:
      tpms::compose_diag(
#if TPMS_ENABLE_DIAG
          gDiagSession.state() != tpms::DiagState::disabled,
#else
          false,
#endif
          tpms::keyboard_board_detected(), &list);
      break;
    case tpms::UiMode::compare:
    default:
      tpms::compose_compare(gRows, gRowIndices, gRowCount, gUi.wheels(),
                            gUi.compare_cursor(), now_ms, &list);
      break;
  }
  tpms::display_render(list);
}
#endif  // TPMS_ENABLE_DISPLAY

void startPassiveScan() {
  gScan->setAdvertisedDeviceCallbacks(&gCallbacks, false);
  gScan->setActiveScan(false);  // passive: no scan request is ever transmitted
  gScan->setInterval(kScanIntervalMs);
  gScan->setWindow(kScanWindowMs);
  gScan->setDuplicateFilter(false);
  // Installed NimBLE-Arduino 1.4.x (NimBLEScan.h line 65) provides the
  // ASYNCHRONOUS overload: start(duration, scanCompleteCB, is_continue)
  // returns immediately; the controller scans for `duration` seconds and
  // calls onScanComplete when done. The loop task stays free for the
  // keyboard, console and dashboard — no blocking burst.
  gScanComplete = false;
  gScan->start(kScanBurstSeconds, onScanComplete, false);
  gLastScanStartMs = millis();
}

void reportActivity(uint32_t now_ms) {
  char buf[kLineCap];
  for (uint8_t p = 0; p < gRowCount; ++p) {
    const tpms::SensorSlot* slot = gRegistry.slot(gRowIndices[p]);
    if (slot != nullptr) {
      tpms::format_activity_line(*slot, now_ms, buf, sizeof(buf));
      printLine(buf);
    }
  }
}

}  // namespace

#if TPMS_ENABLE_DASHBOARD
// Device-local, read-only JSON status for the dashboard (declared in
// dashboard.h, defined here at external linkage). Voltage appears only when
// a frame carried it; counters are the verified activity counters the
// serial reporter emits. Wheel bindings, both ages and the pending
// assignment are part of the status so the web view matches the device.
namespace tpms {
String dashboard_status_json() {
  String json = "{\"sensors\":[";
  const uint32_t now_ms = millis();
  for (uint8_t p = 0; p < gRowCount; ++p) {
    if (p > 0) {
      json += ",";
    }
    const uint8_t index = gRowIndices[p];
    const SensorSlot* slot = gRegistry.slot(index);
    const SensorSlot::Status st = slot->status(now_ms);
    const Wheel wheel = gUi.wheels().wheel_of(index);
    json += "{\"pseudonym\":\"S" + String(index) + "\"";
    json += ",\"wheel\":" + (wheel == Wheel::unassigned
                                 ? String("null")
                                 : String("\"") + wheel_name(wheel) + "\"");
    json += ",\"freshness\":\"" + String(
        st.freshness == Freshness::fresh ? "fresh"
        : st.freshness == Freshness::stale ? "stale" : "missing") + "\"";
    if (st.has_measurement && st.last_measurement.has_pressure) {
      json += ",\"pressure_bar\":" + String(st.last_measurement.pressure_bar, 2);
    } else {
      json += ",\"pressure_bar\":null";
    }
    if (st.has_measurement && st.last_measurement.has_temperature) {
      json += ",\"temperature_c\":" + String(st.last_measurement.temperature_c, 1);
    } else {
      json += ",\"temperature_c\":null";
    }
    if (st.has_measurement && st.last_measurement.has_battery) {
      json += ",\"battery_volts\":" + String(st.last_measurement.battery_volts, 3);
    } else {
      json += ",\"battery_volts\":null";
    }
    json += ",\"measurement_age_ms\":" +
            (st.has_measurement ? String(st.measurement_age_ms) : String("null"));
    json += ",\"heard_age_ms\":" + String(st.heard_age_ms);
    json += ",\"ever_heard\":" + String(st.ever_heard ? 1 : 0);
    json += ",\"last_rssi_dbm\":" + (st.last.frame.rssi_dbm != 0
                                          ? String(st.last.frame.rssi_dbm)
                                          : String("null"));
    json += ",\"adverts\":" + String(slot->activity().advertisement_count);
    json += ",\"sleep\":" + String(slot->activity().sleep_count);
    json += ",\"awake\":" + String(slot->activity().awake_count);
    json += ",\"rejected\":" + String(slot->activity().rejected_count);
    json += "}";
  }
  json += "],\"assignment\":{\"bound\":" + String(gUi.wheels().assigned_count());
  json += ",\"registry_rows\":" + String(gRowCount);
  json += ",\"registry_capacity\":" + String(tpms::kRegistryMax);
  json += ",\"untracked_frames\":" + String(gUntrackedFrames);
  json += ",\"dropped_frames\":" + String(dropped_frames());
  json += ",\"sightings\":{\"devices\":" + String(gSightings.device_count());
  json += ",\"pinned_raw_retained\":" +
          String(gSightings.device_count() > 0 ? 1 : 0);
  json += "}";
  if (gUi.wheels().has_pending()) {
    if (gUi.wheels().pending_is_clear()) {
      json += ",\"pending\":\"clear all\"";
    } else {
      json += ",\"pending\":\"" + String(wheel_name(gUi.wheels().pending_wheel())) +
              "=pos" + String(gUi.wheels().pending_slot()) + "\"";
    }
  } else {
    json += ",\"pending\":null";
  }
  json += "}}";
  return json;
}
}  // namespace tpms
#endif  // TPMS_ENABLE_DASHBOARD

void setup() {
  Serial.begin(115200);
  // USB CDC may enumerate after boot; a bounded wait keeps serial output
  // visible without depending on the host being attached.
  const uint32_t serial_deadline = millis() + 1500UL;
  while (!Serial && static_cast<int32_t>(serial_deadline - millis()) > 0) {
    delay(10);
  }
  Serial.println("tpms-passive: build-only slice, flashing gated, board revision unverified");

  // NEVER format on mount failure: existing files (owner data, logs) must
  // survive. Persistence is best-effort; live monitoring never depends on it.
  gStorageOk = LittleFS.begin(false);
  if (!gStorageOk) {
    Serial.println("storage: LittleFS unavailable (not formatted; sightings "
                   "persistence disabled, live monitoring continues)");
  }
  gRegistry.set_binding_probe(registry_row_bound, nullptr);
  const tpms::LoadResult loaded = tpms::load_assignments(gAssignmentStorage);
  if (loaded.ok) {
    gSavedCount = loaded.binding_count;
    for (uint8_t i = 0; i < gSavedCount; ++i) {
      gSavedBindings[i] = loaded.bindings[i];
    }
    Serial.printf("bindings: restored %u from flash (resolve when heard)\n",
                  static_cast<unsigned>(gSavedCount));
  } else {
    Serial.println("bindings: none stored (defaults)");
  }
  if (gStorageOk) {
    static uint8_t buf[tpms::kSightingsRecordMaxBytes];  // never the loop stack
    size_t len = 0;
    if (gSightingsStorage.read(buf, sizeof(buf), &len) &&
        gSightings.persist_decode(buf, len)) {
      gSightings.rebase();
      Serial.printf("sightings: restored %u devices (times rebased)\n",
                    static_cast<unsigned>(gSightings.device_count()));
    }
  }

  NimBLEDevice::init("tpms-passive");
  gScan = NimBLEDevice::getScan();
  startPassiveScan();
  gLastActivityMs = millis();

  Serial.println("tpms-passive: scanning (passive mode; no scan requests transmitted)");
  Serial.println("console: type help for wheel assignment (stage, confirm, undo)");
#if TPMS_ENABLE_DASHBOARD
#ifdef TPMS_DASHBOARD_SSID
#ifdef TPMS_DASHBOARD_PASSWORD
  tpms::dashboard_begin(TPMS_DASHBOARD_SSID, TPMS_DASHBOARD_PASSWORD);
  Serial.println("tpms-dashboard: AP up with operator-provided credentials, read-only status");
#else
  Serial.println("tpms-dashboard: NOT started (TPMS_DASHBOARD_SSID set without TPMS_DASHBOARD_PASSWORD; no open AP)");
#endif
#else
  Serial.println("tpms-dashboard: compiled but NOT started (no -DTPMS_DASHBOARD_SSID/-DTPMS_DASHBOARD_PASSWORD provided)");
#endif
#endif
#if TPMS_ENABLE_DISPLAY
  tpms::display_begin();
  Serial.println("ui: keyboard primary (physically unverified), console secondary");
#endif
#if TPMS_ENABLE_DIAG
  tpms::diag_transport_begin(&gDiagSession);
  Serial.println("diag: manual mode available; disabled by default; radio step not implemented");
#endif
}

void loop() {
  const uint32_t now_ms = millis();

  // The async scan calls onScanComplete when the burst ends; restart it
  // here on the loop task (plus the guard if the controller ever stalls).
  if (gScan != nullptr && !gScan->isScanning() &&
      (gScanComplete ||
       static_cast<uint32_t>(now_ms - gLastScanStartMs) > kScanRestartGuardMs)) {
    startPassiveScan();
  }

  // Fold decoded frames into the slot table (loop task only: no
  // cross-task mutation of slots, controller or serial).
  drainPending();

  // Apply an operator-confirmed row release (r key / console release):
  // frees an UNBOUND registry row so the next new sensor can take it.
  // consume returns the registry INDEX resolved at stage time. There is
  // no undo for a release; a bound row was refused at stage time.
  const uint8_t released = gUi.consume_confirmed_release();
  if (released != tpms::kNoRegistryIndex &&
      !gUi.wheels().slot_assigned(released) && gRegistry.release(released)) {
    buildRows();
    char buf[kLineCap];
    std::snprintf(buf, sizeof(buf),
                  "S%u released by operator (unbound; awaiting a new "
                  "sensor)",
                  static_cast<unsigned>(released));
    printLine(buf);
  }

  if (static_cast<uint32_t>(now_ms - gLastActivityMs) >= kActivityPeriodMs) {
    gLastActivityMs = now_ms;
    reportActivity(now_ms);
  }
  // Sightings snapshot: at most every 300 s AND only when dirty, so
  // traffic can never wear flash. Full unpinned raw logs stay in RAM.
  static uint32_t last_snapshot_ms = 0;
  static uint8_t snapshot_buf[tpms::kSightingsRecordMaxBytes];  // file scope
  if (gStorageOk && gSightings.dirty() &&
      static_cast<uint32_t>(now_ms - last_snapshot_ms) >= 300000UL) {
    uint8_t* buf = snapshot_buf;
    const size_t len = gSightings.persist_encode(buf, sizeof(snapshot_buf));
    if (len > 0 && gSightingsStorage.write(buf, len)) {
      gSightings.clear_dirty();
    }
    last_snapshot_ms = now_ms;
  }

  handleConsole(now_ms);

#if TPMS_ENABLE_DASHBOARD
  tpms::dashboard_tick();
#endif
#if TPMS_ENABLE_DIAG
  tpms::diag_transport_tick(now_ms);
#endif
#if TPMS_ENABLE_DISPLAY
  renderDisplay(now_ms);
#endif

  // Tiny scheduling backoff; the scan itself runs on the NimBLE task, so the
  // loop never blocks on radio work and the task watchdog stays fed.
  delay(10);
}
