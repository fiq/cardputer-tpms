// TPMS protocol decode — frozen contract (T1).
//
// Pure C++17, no Arduino/BLE/STL-heap dependency, usable on host and device.
// Decode rules follow the upstream-documented Tesla TPMS advertisement layout
// (knowledge entry CON-001). Nothing here is a vendor specification; awake
// vectors in tests are synthetic and labelled so.
#pragma once

#include <cstddef>
#include <cstdint>

namespace tpms {

// Bluetooth SIG company identifier 0x022B == 555 == "Tesla, Inc.".
// Shared with Tesla vehicles and phone keys: it is NOT sensor identity.
constexpr uint16_t kTeslaCompanyId = 0x022B;

// Minimum manufacturer-data length of any frame: up to and including status.
constexpr size_t kMinSleepFrameLen = 3;

// Minimum manufacturer-data length needed to decode a full reading.
constexpr size_t kMinReadingFrameLen = 8;

// status values below this mean "asleep / no fresh measurement".
constexpr uint8_t kStatusAwakeMin = 0x05;

// Maximum manufacturer-data length we will ever retain from one frame.
constexpr size_t kMaxFrameLen = 31;

// Plausibility windows (used to reject non-sensor frames, never to correct).
constexpr float kMinPlausibleBar = -0.5F;
constexpr float kMaxPlausibleBar = 10.0F;
constexpr uint16_t kMinPlausibleBatteryMv = 1500;
constexpr uint16_t kMaxPlausibleBatteryMv = 4300;

// Where a frame came from. "diagnostic" bytes are only ever replayed synthetic
// samples: no live GATT path exists in this codebase.
enum class Source : uint8_t {
  advertisement,  // passive BLE advertisement (capture or device)
  replay,        // host replay of a capture file
  diagnostic,     // synthetic TPWheelUnitInfo sample, replay only
};

// Why a frame produced no reading. Order matters for reporting specificity.
enum class Outcome : uint8_t {
  ok,                 // awake reading decoded
  asleep,             // sleep frame: alive, not measuring
  too_short,          // truncated below the bytes the outcome needed
  not_tesla,          // no 0x022B manufacturer element
  not_a_sensor,       // 0x022B but shaped like a vehicle/key, or implausible
  implausible,       // decode landed outside a tyre's physical range
};

// Selectable decode constants (CON-001). The default profile is the
// kPa-absolute / Celsius-native interpretation; the legacy profile reproduces
// the published ESP32 fit bit-for-bit so the two can be A/B'd against a gauge.
struct Profile {
  const char* name;
  float pressure_offset;     // default 100.0
  float pressure_divisor;    // default 100.0 -> bar
  bool celsius_native;       // default true
  float temperature_offset;  // default 50.0
};

extern const Profile kDefaultProfile;  // kPa absolute, degC + 50
extern const Profile kLegacyProfile;    // psi = (raw-100)/7, degF = raw-1

// One retained frame: the manufacturer payload (company id already stripped),
// preserved verbatim together with its receipt metadata.
struct Frame {
  Source source;
  int16_t rssi_dbm;      // 0 when unknown
  uint32_t received_ms;  // monotonic receipt time supplied by the caller
  uint8_t length;        // payload length in bytes
  uint8_t bytes[kMaxFrameLen];
};

// A decode result. Field flags are authority: a false flag means "the frame did
// not carry this", which the reporter must render as unavailable, never zero.
struct Reading {
  Outcome outcome;
  bool awake;
  bool has_pressure;
  bool has_temperature;
  bool has_battery;
  float pressure_bar;      // valid iff has_pressure
  float temperature_c;     // valid iff has_temperature
  float battery_volts;     // valid iff has_battery
  uint8_t status;          // raw status byte
  uint16_t raw_pressure;   // diagnostics only
  uint8_t raw_temperature; // diagnostics only
  uint16_t raw_battery_mv; // diagnostics only
  uint8_t raw_byte0;       // unknown field, kept as a diagnostic
  uint8_t raw_byte1;       // unknown/counter field, kept as a diagnostic
  Frame frame;             // verbatim input
};

// Shape check: does this 0x022B manufacturer payload look like a TPMS sensor
// (short sleep frame, or full frame with a plausible cell voltage) rather than
// a vehicle or key advertisement? Company id alone is never identity.
bool looks_like_tpms(const uint8_t* payload, size_t len);

// Walk a complete raw advertisement (AD structures included) and find the
// Tesla manufacturer payload. On success fills *out (source, rssi, received_ms
// taken from the arguments) and returns true. Never allocates.
bool extract_tesla_payload(const uint8_t* advertisement, size_t len,
                           Source source, int16_t rssi_dbm, uint32_t received_ms,
                           Frame* out);

// Decode one manufacturer payload (company id stripped). Never guesses: too
// short, implausible or non-sensor frames return an Outcome with no field set.
Reading decode(const uint8_t* payload, size_t len, const Profile& profile);

// Convenience: extract + shape check + decode from a full advertisement.
Reading decode_advertisement(const uint8_t* advertisement, size_t len,
                             const Profile& profile, Source source,
                             int16_t rssi_dbm, uint32_t received_ms);

const char* outcome_name(Outcome outcome);

}  // namespace tpms
