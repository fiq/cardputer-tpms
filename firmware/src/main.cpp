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
#include <NimBLEDevice.h>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "tpms/diag_session.h"
#include "tpms/display.h"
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

// Four wheels. Slot index 0..3 is assigned in order of first sighting: the
// slot is therefore a pseudonym. A slot only becomes a wheel position when
// an operator stages AND confirms a manual binding; sighting order and
// signal strength are never used as identity.
constexpr uint8_t kMaxSlots = 4;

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

struct SlotEntry {
  bool assigned;
  NimBLEAddress address;
  tpms::SensorSlot slot;
};

// Constructed up front; `assigned` gates whether a slot has an owner yet.
SlotEntry gSlots[kMaxSlots] = {
    {false, NimBLEAddress(), tpms::SensorSlot(0, gSlotConfig)},
    {false, NimBLEAddress(), tpms::SensorSlot(1, gSlotConfig)},
    {false, NimBLEAddress(), tpms::SensorSlot(2, gSlotConfig)},
    {false, NimBLEAddress(), tpms::SensorSlot(3, gSlotConfig)},
};

// Journey IA controller: owns the wheel assignment; driven by the keyboard
// (primary) and the serial console (secondary) with identical semantics.
tpms::UiController gUi;

NimBLEScan* gScan = nullptr;
uint32_t gLastActivityMs = 0;
uint32_t gLastScanStartMs = 0;
uint32_t gLastDisplayMs = 0;
uint8_t gAssignedCount = 0;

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

void printSlot(const SlotEntry& entry, uint32_t now_ms) {
  char buf[kLineCap];
  tpms::format_slot_line(entry.slot, now_ms, buf, sizeof(buf));
  printLine(buf);
}

// Fold one decoded frame into the slot table (LOOP TASK ONLY). Slots are
// pseudonyms: first-sighting order with holes reused after an operator
// release. Bounded displacement — a live candidate or a wheel-bound slot
// is never evicted, and an unbound slot must have been quiet for
// kCandidateQuietMs. Frames beyond the four slots are counted as
// UNTRACKED FRAMES (per rejected frame, not unique sensors).
void foldFrame(const NimBLEAddress& address, const tpms::Reading& reading) {
  for (uint8_t i = 0; i < gAssignedCount; ++i) {
    if (gSlots[i].assigned && gSlots[i].address == address) {
      gSlots[i].slot.observe(reading);
      printSlot(gSlots[i], millis());
      return;
    }
  }
  // A released slot leaves a hole: new sensors fill holes first.
  uint8_t hole = kNoSlotIdx;
  for (uint8_t i = 0; i < kMaxSlots; ++i) {
    if (!gSlots[i].assigned) {
      hole = i;
      break;
    }
  }
  if (hole != kNoSlotIdx) {
    SlotEntry& entry = gSlots[hole];
    entry.assigned = true;
    entry.address = address;
    if (hole >= gAssignedCount) {
      gAssignedCount = static_cast<uint8_t>(hole + 1);
    }
    entry.slot = tpms::SensorSlot(hole, gSlotConfig);
    entry.slot.observe(reading);
    printSlot(entry, millis());
    return;
  }
  if (gAssignedCount < kMaxSlots) {
    SlotEntry& entry = gSlots[gAssignedCount];
    entry.assigned = true;
    entry.address = address;
    ++gAssignedCount;
    entry.slot.observe(reading);
    printSlot(entry, millis());
    return;
  }
  // Table full: displace only a quiet UNBOUND slot (never a wheel).
  const tpms::SensorSlot* slots[kMaxSlots];
  for (uint8_t i = 0; i < kMaxSlots; ++i) {
    slots[i] = &gSlots[i].slot;
  }
  const uint8_t victim = tpms::choose_displacement_slot(
      slots, gAssignedCount, gUi.wheels(), millis(), kCandidateQuietMs);
  if (victim == tpms::kNoSlot) {
    ++gUntrackedFrames;  // per rejected FRAME, not unique sensors
    return;
  }
  SlotEntry& entry = gSlots[victim];
  const uint32_t quiet_ms =
      millis() - entry.slot.activity().last_seen_ms;
  entry.address = address;
  entry.slot = tpms::SensorSlot(victim, gSlotConfig);  // fresh pseudonym
  entry.slot.observe(reading);
  char buf[kLineCap];
  std::snprintf(buf, sizeof(buf),
                "slot=%u reused (was unbound, quiet %lus)",
                static_cast<unsigned>(victim),
                static_cast<unsigned long>(quiet_ms / 1000));
  printLine(buf);
  printSlot(entry, millis());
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
  for (uint8_t i = 0; i < gAssignedCount; ++i) {
    if (!gSlots[i].assigned) {
      continue;  // released hole: no sensor to report
    }
    const tpms::SensorSlot::Status st = gSlots[i].slot.status(millis());
    const tpms::Wheel wheel = gUi.wheels().wheel_of(i);
    const int16_t rssi = st.last.frame.rssi_dbm;
    std::snprintf(buf, sizeof(buf),
                  "slot=%u wheel=%s rssi=%ddBm measured=%lums ago "
                  "packet=%lums ago",
                  static_cast<unsigned>(i), tpms::wheel_name(wheel),
                  static_cast<int>(rssi),
                  static_cast<unsigned long>(
                      st.has_measurement ? st.measurement_age_ms : 0),
                  static_cast<unsigned long>(st.heard_age_ms));
    printLine(buf);
  }
  if (gAssignedCount == 0) {
    printLine("no sensors seen yet");
  }
  char extra[kLineCap];
  std::snprintf(extra, sizeof(extra),
                "candidates: %u slots, %lu untracked frames (beyond 4), "
                "%lu dropped",
                static_cast<unsigned>(gAssignedCount),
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
    const uint8_t slot = gUi.wheels().slot_of(wheel);
    if (slot == tpms::kNoSlot) {
      std::snprintf(buf, sizeof(buf), "wheel=%s slot=unassigned",
                    tpms::wheel_name(wheel));
    } else {
      std::snprintf(buf, sizeof(buf), "wheel=%s slot=%u",
                    tpms::wheel_name(wheel), static_cast<unsigned>(slot));
    }
    printLine(buf);
  }
  if (gUi.wheels().has_pending()) {
    if (gUi.wheels().pending_is_clear()) {
      printLine("pending: clear all wheels (confirm or cancel)");
    } else {
      std::snprintf(buf, sizeof(buf),
                    "pending: %s = slot %u (confirm or cancel)",
                    tpms::wheel_name(gUi.wheels().pending_wheel()),
                    static_cast<unsigned>(gUi.wheels().pending_slot()));
      printLine(buf);
    }
  } else {
    printLine("no pending change (type confirm after assign)");
  }
}

// Candidate listing for unbound sensors, strongest signal first. The words
// matter: signal strength is a hint for a human decision, never an identity
// proof — the operator confirms every binding explicitly.
void printCandidates() {
  uint8_t candidates[kMaxSlots];
  uint8_t count = 0;
  for (uint8_t i = 0; i < gAssignedCount; ++i) {
    if (gSlots[i].assigned && !gUi.wheels().slot_assigned(i)) {
      candidates[count++] = i;
    }
  }
  if (count == 0) {
    printLine("no unassigned candidates");
    return;
  }
  // Selection sort by strongest last RSSI: bounded (<=4 slots), no heap.
  for (uint8_t i = 0; i < count; ++i) {
    for (uint8_t j = static_cast<uint8_t>(i + 1); j < count; ++j) {
      const int16_t rssi_i =
          gSlots[candidates[i]].slot.status(millis()).last.frame.rssi_dbm;
      const int16_t rssi_j =
          gSlots[candidates[j]].slot.status(millis()).last.frame.rssi_dbm;
      if (rssi_j > rssi_i) {
        const uint8_t tmp = candidates[i];
        candidates[i] = candidates[j];
        candidates[j] = tmp;
      }
    }
  }
  char buf[kLineCap];
  for (uint8_t i = 0; i < count; ++i) {
    const int16_t rssi =
        gSlots[candidates[i]].slot.status(millis()).last.frame.rssi_dbm;
    std::snprintf(buf, sizeof(buf),
                  "candidate slot=%u sig=%ddBm (strongest signal is a hint, "
                  "not identity)",
                  static_cast<unsigned>(candidates[i]),
                  static_cast<int>(rssi));
    printLine(buf);
  }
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
                                     gAssignedCount)) {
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
        if (slot >= gAssignedCount || !gSlots[slot].assigned) {
          printLine("no sensor in that slot (see: slots)");
        } else if (gUi.stage_release(static_cast<uint8_t>(slot),
                                     gAssignedCount)) {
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
        gUi.console_detail(tpms::kNoSlot, gAssignedCount);
        printLine("detail off (compare view)");
      } else {
        unsigned slot = 0;
        if (std::sscanf(line, "detail %u", &slot) == 1) {
          gUi.console_detail(static_cast<uint8_t>(slot), gAssignedCount);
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
    gUi.key(key, gAssignedCount);
  }

  if (static_cast<uint32_t>(now_ms - gLastDisplayMs) < kDisplayPeriodMs) {
    return;
  }
  gLastDisplayMs = now_ms;
  const tpms::SensorSlot* slots[kMaxSlots];
  for (uint8_t i = 0; i < gAssignedCount; ++i) {
    slots[i] = &gSlots[i].slot;
  }
  tpms::DrawList list;
  switch (gUi.mode()) {
    case tpms::UiMode::discover:
      tpms::compose_discover(slots, gAssignedCount, gUi.selected(), now_ms,
                             &list);
      if (gUi.has_pending_release()) {
        tpms::add_release_banner(gUi.pending_release(), &list);
      }
      break;
    case tpms::UiMode::assign:
      tpms::compose_assign(slots, gAssignedCount, gUi.candidate(),
                           gUi.wheel_cursor(), now_ms, &list);
      if (gUi.wheels().has_pending()) {
        tpms::add_pending_banner(gUi.wheels(), &list);
      }
      break;
    case tpms::UiMode::wheel:
      if (gUi.wheel_slot() < gAssignedCount) {
        tpms::compose_wheel(slots, gAssignedCount, gUi.wheels(),
                            gUi.wheel_slot(), now_ms, &list);
      } else {
        tpms::compose_compare(slots, gAssignedCount, gUi.wheels(),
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
      tpms::compose_compare(slots, gAssignedCount, gUi.wheels(),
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
  for (uint8_t i = 0; i < gAssignedCount; ++i) {
    tpms::format_activity_line(gSlots[i].slot, now_ms, buf, sizeof(buf));
    printLine(buf);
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
  String json = "{\"slots\":[";
  const uint32_t now_ms = millis();
  for (uint8_t i = 0; i < gAssignedCount; ++i) {
    if (i > 0) {
      json += ",";
    }
    const tpms::SensorSlot::Status st = gSlots[i].slot.status(now_ms);
    const tpms::Wheel wheel = gUi.wheels().wheel_of(i);
    const int16_t rssi = st.last.frame.rssi_dbm;
    json += "{\"slot\":" + String(gSlots[i].slot.slot_index());
    json += ",\"wheel\":" + (wheel == tpms::Wheel::unassigned
                                 ? String("null")
                                 : String("\"") + wheel_name(wheel) + "\"");
    json += ",\"freshness\":\"" + String(
        st.freshness == tpms::Freshness::fresh ? "fresh"
        : st.freshness == tpms::Freshness::stale ? "stale" : "missing") + "\"";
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
    json += ",\"last_rssi_dbm\":" + (rssi != 0 ? String(rssi) : String("null"));
    json += ",\"adverts\":" + String(gSlots[i].slot.activity().advertisement_count);
    json += ",\"sleep\":" + String(gSlots[i].slot.activity().sleep_count);
    json += ",\"awake\":" + String(gSlots[i].slot.activity().awake_count);
    json += ",\"rejected\":" + String(gSlots[i].slot.activity().rejected_count);
    json += "}";
  }
  json += "],\"assignment\":{\"bound\":" + String(gUi.wheels().assigned_count());
  json += ",\"untracked_frames\":" + String(gUntrackedFrames);
  json += ",\"dropped_frames\":" + String(dropped_frames());
  if (gUi.wheels().has_pending()) {
    if (gUi.wheels().pending_is_clear()) {
      json += ",\"pending\":\"clear all\"";
    } else {
      json += ",\"pending\":\"" + String(wheel_name(gUi.wheels().pending_wheel())) +
              "=S" + String(gUi.wheels().pending_slot()) + "\"";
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

  // Apply an operator-confirmed slot release (r key / console release):
  // frees an UNBOUND slot so the next new sensor can take it. The slot's
  // history is discarded deliberately; there is no undo for a release.
  const uint8_t released = gUi.consume_confirmed_release();
  if (released != tpms::kNoSlot && released < kMaxSlots &&
      gSlots[released].assigned && !gUi.wheels().slot_assigned(released)) {
    gSlots[released].assigned = false;
    gSlots[released].address = NimBLEAddress();
    gSlots[released].slot = tpms::SensorSlot(released, gSlotConfig);
    char buf[kLineCap];
    std::snprintf(buf, sizeof(buf),
                  "slot=%u released by operator (unbound; awaiting a new "
                  "sensor)",
                  static_cast<unsigned>(released));
    printLine(buf);
  }

  if (static_cast<uint32_t>(now_ms - gLastActivityMs) >= kActivityPeriodMs) {
    gLastActivityMs = now_ms;
    reportActivity(now_ms);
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
