// TPMS sensor slot state — implementation of the frozen state.h contract.
#include "tpms/state.h"

namespace tpms {
namespace {

uint32_t age_of(uint32_t now_ms, uint32_t then_ms) {
  return now_ms >= then_ms ? now_ms - then_ms : 0;
}

}  // namespace

SensorSlot::SensorSlot(uint8_t slot_index, const SlotConfig& config)
    : slot_(slot_index), config_(config), counters_{}, last_{},
      last_awake_{}, ever_heard_(false) {}

void SensorSlot::observe(const Reading& reading) {
  ++counters_.advertisement_count;
  const uint32_t received_ms = reading.frame.received_ms;
  if (!ever_heard_) {
    counters_.first_seen_ms = received_ms;
    ever_heard_ = true;
  }
  counters_.last_seen_ms = received_ms;

  if (reading.outcome == Outcome::ok) {
    // awake_window_ms tracks last_awake - first_awake without a dedicated
    // first-awake field: extend the existing span by the new inter-awake gap.
    if (counters_.awake_count > 0) {
      counters_.awake_window_ms += age_of(received_ms, counters_.last_measurement_ms);
    }
    ++counters_.awake_count;
    counters_.last_measurement_ms = received_ms;
    last_awake_ = reading;  // keep the measured values across later sleep
  } else if (reading.outcome == Outcome::asleep) {
    ++counters_.sleep_count;
  } else {
    ++counters_.rejected_count;
  }

  last_ = reading;
}

SensorSlot::Status SensorSlot::status(uint32_t now_ms) const {
  Status status{};
  status.ever_heard = ever_heard_;
  status.has_measurement = counters_.awake_count > 0;
  status.measurement_age_ms =
      status.has_measurement ? age_of(now_ms, counters_.last_measurement_ms) : 0;
  status.heard_age_ms = ever_heard_ ? age_of(now_ms, counters_.last_seen_ms) : 0;
  if (!status.has_measurement) {
    status.freshness = Freshness::missing;
  } else if (status.measurement_age_ms > config_.fresh_window_ms) {
    status.freshness = Freshness::stale;
  } else {
    status.freshness = Freshness::fresh;
  }
  status.last = last_;
  status.last_measurement = last_awake_;
  return status;
}

const ActivityCounters& SensorSlot::activity() const { return counters_; }

uint8_t SensorSlot::slot_index() const { return slot_; }

}  // namespace tpms
