// Shared fixture builders. Every awake vector is synthetic: the only real
// captured frame is the sleep frame 01 fe 03 recorded in CON-001.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "tpms/protocol.h"

namespace tpms_fixture {

// The real captured sleep payload (manufacturer data after the company id).
inline std::vector<uint8_t> real_sleep_payload() { return {0x01, 0xFE, 0x03}; }

// Synthetic nominal awake payload: raw pressure 390, raw temperature 72,
// battery 3050 mV. Built from the upstream-documented layout, not a capture.
inline std::vector<uint8_t> nominal_awake_payload() {
  return {0x01, 0x02, 0x0A, 0x86, 0x01, 0x48, 0xEA, 0x0B};
}

// Wrap a manufacturer payload in a complete advertisement AD stream.
inline std::vector<uint8_t> advertisement(const std::vector<uint8_t>& payload) {
  const uint8_t ad_len =
      static_cast<uint8_t>(1 + 2 + payload.size());  // type + company id + data
  std::vector<uint8_t> out;
  out.push_back(0x02);  // flags AD
  out.push_back(0x01);
  out.push_back(0x06);
  out.push_back(ad_len);
  out.push_back(0xFF);
  out.push_back(0x2B);
  out.push_back(0x02);
  out.insert(out.end(), payload.begin(), payload.end());
  return out;
}

inline tpms::Reading decode_payload(const std::vector<uint8_t>& payload,
                                    const tpms::Profile& profile =
                                        tpms::kDefaultProfile,
                                    tpms::Source source =
                                        tpms::Source::advertisement,
                                    int16_t rssi = -60,
                                    uint32_t received_ms = 1000) {
  const std::vector<uint8_t> adv = advertisement(payload);
  return tpms::decode_advertisement(adv.data(), adv.size(), profile, source,
                                    rssi, received_ms);
}

}  // namespace tpms_fixture
