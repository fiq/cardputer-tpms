// TPMS serial reporter — implementation of the frozen report.h contract.
#include "tpms/report.h"

#include <cstdarg>
#include <cstdio>

namespace tpms {
namespace {

const char* freshness_name(Freshness freshness) {
  switch (freshness) {
    case Freshness::fresh:
      return "fresh";
    case Freshness::stale:
      return "stale";
    case Freshness::missing:
      return "missing";
  }
  return "missing";
}

const char* source_name(Source source) {
  switch (source) {
    case Source::advertisement:
      return "advertisement";
    case Source::replay:
      return "replay";
    case Source::diagnostic:
      return "diagnostic-synthetic";
  }
  return "unknown";
}

void append(char* buf, size_t cap, size_t* offset, const char* format, ...) {
  if (*offset >= cap) {
    return;
  }
  va_list args;
  va_start(args, format);
  const int written = std::vsnprintf(buf + *offset, cap - *offset, format, args);
  va_end(args);
  if (written < 0) {
    return;
  }
  const size_t room = cap - *offset;
  if (static_cast<size_t>(written) >= room) {
    *offset = cap - 1;  // truncated; keep the terminator
    return;
  }
  *offset += static_cast<size_t>(written);
}

}  // namespace

size_t format_slot_line(const SensorSlot& slot, uint32_t now_ms, char* buf,
                        size_t cap) {
  if (buf == nullptr || cap == 0) {
    return 0;
  }
  buf[0] = '\0';
  size_t offset = 0;

  const SensorSlot::Status status = slot.status(now_ms);
  append(buf, cap, &offset,
         "slot=%u state=%s age=%ums", static_cast<unsigned>(slot.slot_index()),
         freshness_name(status.freshness),
         static_cast<unsigned>(status.measurement_age_ms));

  // Values come from the last AWAKE reading: a sleep frame after a
  // measurement must not erase the values the operator already earned.
  if (status.has_measurement && status.last_measurement.has_pressure) {
    append(buf, cap, &offset, " pressure=%.1fkPa",
           static_cast<double>(status.last_measurement.pressure_bar) * 100.0);
  } else {
    append(buf, cap, &offset, " pressure=unavailable");
  }
  if (status.has_measurement && status.last_measurement.has_temperature) {
    append(buf, cap, &offset, " temperature=%.1fC",
           static_cast<double>(status.last_measurement.temperature_c));
  } else {
    append(buf, cap, &offset, " temperature=unavailable");
  }
  if (status.has_measurement && status.last_measurement.has_battery) {
    append(buf, cap, &offset, " battery=%.3fV",
           static_cast<double>(status.last_measurement.battery_volts));
  } else {
    append(buf, cap, &offset, " battery=unavailable");
  }

  append(buf, cap, &offset, " source=%s rssi=%d",
         source_name(status.last.frame.source),
         static_cast<int>(status.last.frame.rssi_dbm));
  return offset;
}

size_t format_activity_line(const SensorSlot& slot, uint32_t now_ms, char* buf,
                            size_t cap) {
  if (buf == nullptr || cap == 0) {
    return 0;
  }
  buf[0] = '\0';
  size_t offset = 0;

  const ActivityCounters& activity = slot.activity();
  const SensorSlot::Status status = slot.status(now_ms);
  const uint32_t first_seen_age =
      activity.first_seen_ms != 0 ? now_ms - activity.first_seen_ms : 0;
  const uint32_t last_seen_age =
      status.ever_heard ? status.heard_age_ms : 0;

  append(buf, cap, &offset,
         "slot=%u activity adverts=%u sleep=%u awake=%u rejected=%u "
         "first_seen=%ums ago last_seen=%ums ago awake_window=%ums",
         static_cast<unsigned>(slot.slot_index()),
         static_cast<unsigned>(activity.advertisement_count),
         static_cast<unsigned>(activity.sleep_count),
         static_cast<unsigned>(activity.awake_count),
         static_cast<unsigned>(activity.rejected_count),
         static_cast<unsigned>(first_seen_age),
         static_cast<unsigned>(last_seen_age),
         static_cast<unsigned>(activity.awake_window_ms));
  return offset;
}

}  // namespace tpms
