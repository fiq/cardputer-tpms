// TPMS advertisement decode — implementation of the frozen protocol.h contract.
//
// Pure C++17: no exceptions, no heap, no Arduino/BLE dependency, no wall clock.
// Decode rules follow the upstream-documented layout recorded in CON-001.
#include "tpms/protocol.h"

#include <cmath>

namespace tpms {
namespace {

constexpr float kPsiPerBar = 14.5037737730F;

uint16_t le16(const uint8_t* p) {
  return static_cast<uint16_t>(static_cast<uint16_t>(p[0]) |
                               (static_cast<uint16_t>(p[1]) << 8));
}

float round_to(float value, float scale) {
  return std::round(value * scale) / scale;
}

void fill_frame(Frame& frame, const uint8_t* payload, size_t len, Source source,
                int16_t rssi_dbm, uint32_t received_ms) {
  frame.source = source;
  frame.rssi_dbm = rssi_dbm;
  frame.received_ms = received_ms;
  const size_t kept = len > kMaxFrameLen ? kMaxFrameLen : len;
  frame.length = static_cast<uint8_t>(kept);
  for (size_t i = 0; i < kept; ++i) {
    frame.bytes[i] = payload[i];
  }
  for (size_t i = kept; i < kMaxFrameLen; ++i) {
    frame.bytes[i] = 0;
  }
}

// Copy the raw diagnostic bytes that are actually present. Does not set any
// published-field flag: callers decide what a frame is allowed to publish.
void fill_raw(Reading& reading, const uint8_t* payload, size_t len) {
  if (len >= 1) {
    reading.raw_byte0 = payload[0];
  }
  if (len >= 2) {
    reading.raw_byte1 = payload[1];
  }
  if (len >= 3) {
    reading.status = payload[2];
  }
  if (len >= 5) {
    reading.raw_pressure = le16(payload + 3);
  }
  if (len >= 6) {
    reading.raw_temperature = payload[5];
  }
  if (len >= 8) {
    reading.raw_battery_mv = le16(payload + 6);
  }
}

bool plausible_battery(uint16_t mv) {
  return mv >= kMinPlausibleBatteryMv && mv <= kMaxPlausibleBatteryMv;
}

}  // namespace

const Profile kDefaultProfile = {"default", 100.0F, 100.0F, true, 50.0F};
const Profile kLegacyProfile = {"legacy", 100.0F, 7.0F * kPsiPerBar, false,
                                1.0F};

bool looks_like_tpms(const uint8_t* payload, size_t len) {
  if (payload == nullptr || len < kMinSleepFrameLen) {
    return false;
  }
  if (payload[2] < kStatusAwakeMin) {
    // A sleeping sensor only sends the status byte; a Tesla vehicle/key
    // advertisement is not this short.
    return len <= 16;
  }
  if (len < kMinReadingFrameLen) {
    return false;
  }
  return plausible_battery(le16(payload + 6));
}

bool extract_tesla_payload(const uint8_t* advertisement, size_t len,
                           Source source, int16_t rssi_dbm,
                           uint32_t received_ms, Frame* out) {
  if (advertisement == nullptr || out == nullptr) {
    return false;
  }
  size_t i = 0;
  while (i < len) {
    const size_t ad_len = advertisement[i];
    if (ad_len == 0 || i + 1 + ad_len > len) {
      // Malformed or truncated AD stream: never guess at the remainder.
      return false;
    }
    const uint8_t ad_type = advertisement[i + 1];
    if (ad_type == 0xFF && ad_len >= 3) {
      const uint8_t* body = advertisement + i + 2;
      const size_t body_len = ad_len - 1;
      if (le16(body) == kTeslaCompanyId) {
        const size_t payload_len = body_len - 2;
        if (payload_len > kMaxFrameLen) {
          return false;  // cannot retain verbatim
        }
        fill_frame(*out, body + 2, payload_len, source, rssi_dbm, received_ms);
        return true;
      }
    }
    i += 1 + ad_len;
  }
  return false;
}

Reading decode(const uint8_t* payload, size_t len, const Profile& profile) {
  Reading reading{};
  reading.outcome = Outcome::too_short;
  reading.frame.source = Source::advertisement;
  if (payload != nullptr) {
    fill_frame(reading.frame, payload, len, Source::advertisement, 0, 0);
  }

  if (payload == nullptr || len < kMinSleepFrameLen) {
    return reading;
  }
  fill_raw(reading, payload, len);
  const uint8_t status = payload[2];

  if (status < kStatusAwakeMin) {
    if (len > 16) {
      // Not a short sleep frame; a vehicle/key advert must never decode.
      reading.outcome = Outcome::not_a_sensor;
      return reading;
    }
    // Sleep frame: alive, not measuring. Residual measurement bytes are kept
    // as raw diagnostics only; a plausible battery is the one field reported.
    reading.outcome = Outcome::asleep;
    reading.awake = false;
    if (len >= 8 && plausible_battery(reading.raw_battery_mv)) {
      reading.has_battery = true;
      reading.battery_volts = round_to(reading.raw_battery_mv / 1000.0F, 1000.0F);
    }
    return reading;
  }

  if (len < kMinReadingFrameLen) {
    reading.outcome = Outcome::too_short;
    return reading;
  }
  if (!plausible_battery(reading.raw_battery_mv)) {
    // Awake frame with a battery field no TPMS cell can read: not a sensor.
    reading.outcome = Outcome::not_a_sensor;
    return reading;
  }

  float pressure_bar =
      (static_cast<float>(reading.raw_pressure) - profile.pressure_offset) /
      profile.pressure_divisor;
  if (pressure_bar < kMinPlausibleBar || pressure_bar > kMaxPlausibleBar) {
    reading.outcome = Outcome::implausible;
    return reading;
  }
  if (pressure_bar > -0.2F && pressure_bar < 0.0F) {
    pressure_bar = 0.0F;
  }

  float temperature_c = 0.0F;
  if (profile.celsius_native) {
    temperature_c =
        static_cast<float>(reading.raw_temperature) - profile.temperature_offset;
  } else {
    const float temperature_f =
        static_cast<float>(reading.raw_temperature) - profile.temperature_offset;
    temperature_c = (temperature_f - 32.0F) * 5.0F / 9.0F;
  }

  reading.outcome = Outcome::ok;
  reading.awake = true;
  reading.has_pressure = true;
  reading.has_temperature = true;
  reading.has_battery = true;
  reading.pressure_bar = round_to(pressure_bar, 1000.0F);
  reading.temperature_c = round_to(temperature_c, 10.0F);
  reading.battery_volts = round_to(reading.raw_battery_mv / 1000.0F, 1000.0F);
  return reading;
}

Reading decode_advertisement(const uint8_t* advertisement, size_t len,
                             const Profile& profile, Source source,
                             int16_t rssi_dbm, uint32_t received_ms) {
  Frame frame{};
  if (!extract_tesla_payload(advertisement, len, source, rssi_dbm, received_ms,
                             &frame)) {
    Reading missing{};
    missing.outcome = Outcome::not_tesla;
    return missing;
  }
  Reading reading = decode(frame.bytes, frame.length, profile);
  reading.frame = frame;
  return reading;
}

const char* outcome_name(Outcome outcome) {
  switch (outcome) {
    case Outcome::ok:
      return "ok";
    case Outcome::asleep:
      return "asleep";
    case Outcome::too_short:
      return "too_short";
    case Outcome::not_tesla:
      return "not_tesla";
    case Outcome::not_a_sensor:
      return "not_a_sensor";
    case Outcome::implausible:
      return "implausible";
  }
  return "unknown";
}

}  // namespace tpms
