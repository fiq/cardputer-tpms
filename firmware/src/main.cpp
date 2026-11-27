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
// (the diagnostic radio step is not implemented and fails closed). The
// display/UI was implemented as the smallest surface justified by the UI IA
// document; it is build-verified at most and physically unverified.
//
// The only behaviour here: every advertisement is decoded by the frozen core
// API, folded into at most four sensor slots and rendered as one honest serial
// line per event, plus an activity line every 30 s. Nothing is inferred
// beyond the decoded frame.

#include <Arduino.h>
#include <NimBLEDevice.h>

#include <cstddef>
#include <cstdint>

#include "tpms/diag_session.h"
#include "tpms/protocol.h"
#include "tpms/report.h"
#include "tpms/state.h"

#if TPMS_ENABLE_DASHBOARD
#include "dashboard.h"
#endif
#if TPMS_ENABLE_DISPLAY
#include "ui_display.h"
#endif
#if TPMS_ENABLE_DIAG
#include "diag_transport.h"
#endif

namespace {

// Four wheels. Slot index 0..3 is assigned in order of first sighting as a
// PLACEHOLDER until manual wheel assignment ships with the UI; the mapping is
// therefore a pseudonym, not a physical wheel position.
constexpr uint8_t kMaxSlots = 4;

// Activity/counter summary cadence.
constexpr uint32_t kActivityPeriodMs = 30000UL;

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

NimBLEScan* gScan = nullptr;
uint32_t gLastActivityMs = 0;
uint32_t gLastScanStartMs = 0;
uint8_t gAssignedCount = 0;

void printLine(const char* buf) {
  Serial.println(buf);
}

void printSlot(const SlotEntry& entry, uint32_t now_ms) {
  char buf[kLineCap];
  tpms::format_slot_line(entry.slot, now_ms, buf, sizeof(buf));
  printLine(buf);
}

// Returns the entry that owns this address, assigning the next free slot on
// first sighting of a Tesla-shaped frame. Null when all four slots are taken.
SlotEntry* entryFor(const NimBLEAddress& address) {
  for (uint8_t i = 0; i < gAssignedCount; ++i) {
    if (gSlots[i].assigned && gSlots[i].address == address) {
      return &gSlots[i];
    }
  }
  if (gAssignedCount >= kMaxSlots) {
    return nullptr;
  }
  SlotEntry& entry = gSlots[gAssignedCount];
  entry.assigned = true;
  entry.address = address;
  ++gAssignedCount;
  return &entry;
}

class PassiveScanCallbacks : public NimBLEAdvertisedDeviceCallbacks {
 public:
  void onResult(NimBLEAdvertisedDevice* device) override {
    const uint32_t now_ms = millis();
    const uint8_t* data = device->getPayload();
    const size_t len = device->getPayloadLength();

    const tpms::Reading reading = tpms::decode_advertisement(
        data, len, tpms::kDefaultProfile, tpms::Source::advertisement,
        static_cast<int16_t>(device->getRSSI()), now_ms);

    // Company id alone is not identity: only frames the decoder accepts as a
    // TPMS shape get a slot. Vehicle/key adverts are dropped without noise.
    if (reading.outcome == tpms::Outcome::not_tesla) {
      return;
    }

    SlotEntry* entry = entryFor(device->getAddress());
    if (entry == nullptr) {
      return;  // beyond four units: ignored, never merged into another slot
    }

    entry->slot.observe(reading);
    printSlot(*entry, millis());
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

void handleDiagCommand(uint32_t now_ms) {
  static char line[32];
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
    if (strcmp(line, "diag on") == 0) {
      gDiagSession.enable(now_ms);
      Serial.println("diag=enabled (bounded session; radio step not implemented)");
    } else if (strcmp(line, "diag off") == 0) {
      gDiagSession.disable();
      Serial.println("diag=disabled");
    } else if (strcmp(line, "diag status") == 0) {
      Serial.printf("diag state=%d requests=%u replies=%u armed_not_transmitted=%d\n",
                    static_cast<int>(gDiagSession.state()),
                    static_cast<unsigned>(gDiagSession.requests_used()),
                    static_cast<unsigned>(gDiagSession.replies_ok()),
                    tpms::diag_request_armed_not_transmitted() ? 1 : 0);
    }
  }
}
#endif  // TPMS_ENABLE_DIAG


#if TPMS_ENABLE_DISPLAY
void renderDisplay(uint32_t now_ms) {
  const tpms::SensorSlot* slots[kMaxSlots];
  for (uint8_t i = 0; i < gAssignedCount && i < kMaxSlots; ++i) {
    slots[i] = &gSlots[i].slot;
  }
  tpms::display_render(slots, gAssignedCount, now_ms);
}
#endif  // TPMS_ENABLE_DISPLAY

void startPassiveScan() {
  gScan->setAdvertisedDeviceCallbacks(&gCallbacks, false);
  gScan->setActiveScan(false);  // passive: no scan request is ever transmitted
  gScan->setInterval(kScanIntervalMs);
  gScan->setWindow(kScanWindowMs);
  gScan->setDuplicateFilter(false);
  // NimBLE-Arduino 1.4.x: the two-argument start(duration, is_continue)
  // blocks for `duration` seconds while advertisements flow to the callbacks,
  // so loop() iterates once per scan burst and restarts a stopped scan.
  gScan->start(kScanBurstSeconds, false);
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
// serial reporter emits.
namespace tpms {
String dashboard_status_json() {
  String json = "{\"slots\":[";
  const uint32_t now_ms = millis();
  for (uint8_t i = 0; i < gAssignedCount; ++i) {
    if (i > 0) {
      json += ",";
    }
    const tpms::SensorSlot::Status st = gSlots[i].slot.status(now_ms);
    json += "{\"slot\":" + String(gSlots[i].slot.slot_index());
    json += ",\"freshness\":\"" + String(
        st.freshness == tpms::Freshness::fresh ? "fresh"
        : st.freshness == tpms::Freshness::stale ? "stale" : "missing") + "\"";
    if (st.has_measurement && st.last.has_pressure) {
      json += ",\"pressure_bar\":" + String(st.last.pressure_bar, 2);
    } else {
      json += ",\"pressure_bar\":null";
    }
    if (st.has_measurement && st.last.has_temperature) {
      json += ",\"temperature_c\":" + String(st.last.temperature_c, 1);
    } else {
      json += ",\"temperature_c\":null";
    }
    if (st.has_measurement && st.last.has_battery) {
      json += ",\"battery_volts\":" + String(st.last.battery_volts, 3);
    } else {
      json += ",\"battery_volts\":null";
    }
    json += ",\"adverts\":" + String(gSlots[i].slot.activity().advertisement_count);
    json += ",\"sleep\":" + String(gSlots[i].slot.activity().sleep_count);
    json += ",\"awake\":" + String(gSlots[i].slot.activity().awake_count);
    json += ",\"rejected\":" + String(gSlots[i].slot.activity().rejected_count);
    json += "}";
  }
  json += "]}";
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
#endif
#if TPMS_ENABLE_DIAG
  tpms::diag_transport_begin(&gDiagSession);
  Serial.println("diag: manual mode available; disabled by default; radio step not implemented");
#endif
}

void loop() {
  const uint32_t now_ms = millis();

  // Defensive: continuous scan with duration 0 should not stop, but if the
  // controller resets we restart after a short guard rather than spin.
  if (gScan != nullptr && !gScan->isScanning() &&
      static_cast<uint32_t>(now_ms - gLastScanStartMs) > kScanRestartGuardMs) {
    startPassiveScan();
  }

  if (static_cast<uint32_t>(now_ms - gLastActivityMs) >= kActivityPeriodMs) {
    gLastActivityMs = now_ms;
    reportActivity(now_ms);
  }

#if TPMS_ENABLE_DASHBOARD
  tpms::dashboard_tick();
#endif
#if TPMS_ENABLE_DIAG
  handleDiagCommand(now_ms);
  tpms::diag_transport_tick(now_ms);
#endif
#if TPMS_ENABLE_DISPLAY
  renderDisplay(now_ms);
#endif

  // Tiny scheduling backoff; the scan itself runs on the NimBLE task, so the
  // loop never blocks on radio work and the task watchdog stays fed.
  delay(10);
}
