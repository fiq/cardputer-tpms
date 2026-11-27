// TPMS display layout composer — implementation of the display.h contract.
#include "tpms/display.h"

#include <cstdio>
#include <cstring>

namespace tpms {

void format_age(uint32_t age_ms, char* out, size_t cap) {
  if (age_ms == kNeverAge) {
    std::snprintf(out, cap, "never");
    return;
  }
  const uint32_t seconds = age_ms / 1000;
  if (seconds < 60) {
    std::snprintf(out, cap, "%lus", static_cast<unsigned long>(seconds));
  } else if (seconds < 3600) {
    std::snprintf(out, cap, "%lum", static_cast<unsigned long>(seconds / 60));
  } else {
    std::snprintf(out, cap, "%luh", static_cast<unsigned long>(seconds / 3600));
  }
}

namespace {

void add_rect(DrawList* list, int16_t x, int16_t y, int16_t w, int16_t h,
              uint16_t color) {
  if (list->count >= kMaxDrawOps) {
    return;
  }
  DrawOp& op = list->ops[list->count++];
  op = {};
  op.kind = DrawKind::rect;
  op.x = x;
  op.y = y;
  op.w = w;
  op.h = h;
  op.color = color;
}

void add_text(DrawList* list, int16_t x, int16_t y, uint8_t size,
              uint16_t color, const char* text) {
  if (list->count >= kMaxDrawOps) {
    return;
  }
  DrawOp& op = list->ops[list->count++];
  op = {};
  op.kind = DrawKind::text;
  op.x = x;
  op.y = y;
  op.w = static_cast<int16_t>(6 * size * std::strlen(text));
  op.h = static_cast<int16_t>(8 * size);
  op.color = color;
  op.text_size = size;
  std::strncpy(op.text, text, sizeof(op.text) - 1);
  op.text[sizeof(op.text) - 1] = '\0';
}

const char* freshness_word(Freshness freshness) {
  switch (freshness) {
    case Freshness::fresh:
      return "FRESH";
    case Freshness::stale:
      return "STALE";
    default:
      return "MISSING";
  }
}

uint16_t freshness_color(Freshness freshness) {
  switch (freshness) {
    case Freshness::fresh:
      return kColorFresh;
    case Freshness::stale:
      return kColorStale;
    default:
      return kColorMissing;
  }
}

// Sensor pseudonym word for a slot ("S0".."S3").
void slot_pseudo(uint8_t slot_index, char* out, size_t cap) {
  std::snprintf(out, cap, "S%u", static_cast<unsigned>(slot_index));
}

struct Cell {
  int16_t x;
  int16_t y;
  int16_t w;
  int16_t h;
};

// One grid quadrant: title, state word, primary value, secondary line, ages.
// The wheel position is always the explicit title. An unbound quadrant adds
// the candidate sensor pseudonym as its own word and the "unassigned sig"
// hint line; the signal is a hint, never an identity claim.
void render_cell(const SensorSlot* slot, bool bound, uint8_t slot_index,
                 Wheel wheel, uint32_t now_ms, const Cell& cell,
                 DrawList* out) {
  const int16_t pad = 3;
  const int16_t tx = static_cast<int16_t>(cell.x + pad);
  const int16_t right = static_cast<int16_t>(cell.x + cell.w - pad);

  // Title row: the wheel position word, always explicit, always first.
  const char* title = wheel_name(wheel);
  add_text(out, tx, static_cast<int16_t>(cell.y + 2), kGridTitleSize,
           kColorLabel, title);

  if (slot == nullptr) {
    // No sensor ever seen for this quadrant.
    add_text(out, tx, static_cast<int16_t>(cell.y + 24), kGridTitleSize,
             kColorMuted, "no sensor");
    add_text(out, tx, static_cast<int16_t>(cell.y + 34), kGridTitleSize,
             kColorMuted, "unassigned");
    return;
  }

  // Unbound quadrants name the candidate sensor pseudonym as its own word
  // after the position, so a pseudonym is never mistaken for a position.
  if (!bound) {
    char pseudo[8];
    slot_pseudo(slot_index, pseudo, sizeof(pseudo));
    const int16_t px =
        static_cast<int16_t>(tx + 6 * kGridTitleSize * std::strlen(title) + 6);
    add_text(out, px, static_cast<int16_t>(cell.y + 2), kGridTitleSize,
             kColorMuted, pseudo);
  }

  const SensorSlot::Status status = slot->status(now_ms);

  // State word, right-aligned so it can never collide with the title.
  const char* word = freshness_word(status.freshness);
  const uint16_t word_color = freshness_color(status.freshness);
  const int16_t word_w =
      static_cast<int16_t>(6 * kGridTitleSize * std::strlen(word));
  add_text(out, static_cast<int16_t>(right - word_w),
           static_cast<int16_t>(cell.y + 2), kGridTitleSize, word_color, word);

  // Primary value (pressure): large when it exists; the word unavailable
  // stays small so it can never masquerade as a number. Values come from
  // the last measurement, not the last frame.
  const bool has_values = status.has_measurement;
  char value[36];
  if (has_values && status.last_measurement.has_pressure) {
    std::snprintf(value, sizeof(value), "%.2f bar",
                  static_cast<double>(status.last_measurement.pressure_bar));
    add_text(out, tx, static_cast<int16_t>(cell.y + 13), kGridValueSize,
             status.freshness == Freshness::fresh ? kColorLabel : kColorStale,
             value);
  } else {
    add_text(out, tx, static_cast<int16_t>(cell.y + 13), kGridTitleSize,
             kColorMuted, "pressure unavailable");
  }

  // Secondary line: temperature and battery, words when absent.
  char second[36];
  if (has_values && status.last_measurement.has_temperature &&
      status.last_measurement.has_battery) {
    std::snprintf(second, sizeof(second), "%.1fC %.2fV",
                  static_cast<double>(status.last_measurement.temperature_c),
                  static_cast<double>(status.last_measurement.battery_volts));
  } else if (has_values && status.last_measurement.has_battery) {
    std::snprintf(second, sizeof(second), "temp unavail %.2fV",
                  static_cast<double>(status.last_measurement.battery_volts));
  } else if (has_values && status.last_measurement.has_temperature) {
    std::snprintf(second, sizeof(second), "%.1fC batt unavail",
                  static_cast<double>(status.last_measurement.temperature_c));
  } else {
    std::snprintf(second, sizeof(second), "temp+batt unavailable");
  }
  add_text(out, tx, static_cast<int16_t>(cell.y + 32), kGridTitleSize,
           kColorMuted, second);

  // Ages: measurement age and packet age are separate labelled values.
  char meas[8];
  char pkt[8];
  format_age(status.has_measurement ? status.measurement_age_ms : kNeverAge,
             meas, sizeof(meas));
  format_age(status.heard_age_ms, pkt, sizeof(pkt));
  char ages[36];
  if (status.has_measurement) {
    std::snprintf(ages, sizeof(ages), "meas %s pkt %s", meas, pkt);
  } else {
    std::snprintf(ages, sizeof(ages), "no meas pkt %s", pkt);
  }
  add_text(out, tx, static_cast<int16_t>(cell.y + 42), kGridTitleSize,
           kColorMuted, ages);

  // Unbound quadrants carry the binding state plus the signal hint, both
  // as words: signal strength is a candidate hint, never identity.
  if (!bound) {
    const int16_t rssi = status.last.frame.rssi_dbm;
    char hint[36];
    if (rssi != 0) {
      std::snprintf(hint, sizeof(hint), "unassigned sig %ddBm",
                    static_cast<int>(rssi));
    } else {
      std::snprintf(hint, sizeof(hint), "unassigned sig unknown");
    }
    add_text(out, tx, static_cast<int16_t>(cell.y + 52), kGridTitleSize,
             kColorMuted, hint);
  }
}

}  // namespace

void compose_grid(const SensorSlot* const* slots, uint8_t assigned_count,
                  const WheelAssignment& wheels, uint32_t now_ms,
                  DrawList* out) {
  out->count = 0;
  add_rect(out, 0, 0, kScreenWidth, kScreenHeight, kColorBg);

  // Quadrant geometry: 2x2 cells of 120x62.
  const Wheel wheel_order[kWheelCount] = {
      Wheel::front_left, Wheel::front_right, Wheel::rear_left,
      Wheel::rear_right};
  bool slot_used[4] = {false, false, false, false};
  for (uint8_t w = 0; w < kWheelCount; ++w) {
    const uint8_t bound_slot = wheels.slot_of(wheel_order[w]);
    if (bound_slot != kNoSlot && bound_slot < assigned_count) {
      slot_used[bound_slot] = true;
    }
  }

  uint8_t next_free = 0;  // next unbound sensor to show as a candidate
  for (uint8_t w = 0; w < kWheelCount; ++w) {
    const Cell cell = {static_cast<int16_t>((w % 2) * 120),
                       static_cast<int16_t>((w / 2) * 62), 120, 62};
    const uint8_t bound_slot = wheels.slot_of(wheel_order[w]);
    const bool bound = bound_slot != kNoSlot && bound_slot < assigned_count;
    if (bound) {
      render_cell(slots[bound_slot], true, bound_slot, wheel_order[w], now_ms,
                  cell, out);
      continue;
    }
    // Unbound: show the next unseen sensor as a candidate, or nothing.
    while (next_free < assigned_count && next_free < 4 && slot_used[next_free]) {
      ++next_free;
    }
    if (next_free < assigned_count && next_free < 4) {
      render_cell(slots[next_free], false, next_free, wheel_order[w], now_ms,
                  cell, out);
      slot_used[next_free] = true;
      ++next_free;
    } else {
      render_cell(nullptr, false, kNoSlot, wheel_order[w], now_ms, cell, out);
    }
  }

  // Footer: pending-assignment banner (inverted, high contrast) or the
  // bound-wheel summary.
  const int16_t footer_y = static_cast<int16_t>(kScreenHeight - 9);
  if (wheels.has_pending()) {
    char banner[36];
    if (wheels.pending_is_clear()) {
      std::snprintf(banner, sizeof(banner), "clear all wheels? confirm/cancel");
    } else {
      char pseudo[8];
      slot_pseudo(wheels.pending_slot(), pseudo, sizeof(pseudo));
      std::snprintf(banner, sizeof(banner), "assign %s=%s? confirm/cancel",
                    wheel_name(wheels.pending_wheel()), pseudo);
    }
    add_rect(out, 0, footer_y, kScreenWidth, 9, kColorBannerBg);
    add_text(out, 3, static_cast<int16_t>(footer_y + 1), kGridTitleSize,
             kColorBannerText, banner);
  } else {
    char footer[36];
    std::snprintf(footer, sizeof(footer), "wheels %u/4 bound",
                  static_cast<unsigned>(wheels.assigned_count()));
    add_text(out, 3, static_cast<int16_t>(footer_y + 1), kGridTitleSize,
             kColorMuted, footer);
  }
}

void compose_detail(const SensorSlot* const* slots, uint8_t assigned_count,
                    const WheelAssignment& wheels, uint8_t slot_index,
                    uint32_t now_ms, DrawList* out) {
  out->count = 0;
  add_rect(out, 0, 0, kScreenWidth, kScreenHeight, kColorBg);
  if (slot_index >= assigned_count || slot_index >= 4) {
    add_text(out, 3, 2, kGridTitleSize, kColorMuted, "no such slot");
    add_text(out, 3, 14, kGridTitleSize, kColorMuted,
             "console: detail <slot>");
    return;
  }

  const SensorSlot* slot = slots[slot_index];
  const SensorSlot::Status status = slot->status(now_ms);
  const Wheel wheel = wheels.wheel_of(slot_index);
  const bool bound = wheel != Wheel::unassigned;

  // Title: explicit identity. Bound: wheel word + full name. Unbound:
  // pseudonym plus the word unassigned.
  char title[36];
  if (bound) {
    std::snprintf(title, sizeof(title), "%s %s", wheel_name(wheel),
                  wheel == Wheel::front_left ? "FRONT LEFT"
                  : wheel == Wheel::front_right ? "FRONT RIGHT"
                  : wheel == Wheel::rear_left   ? "REAR LEFT"
                                                 : "REAR RIGHT");
  } else {
    char pseudo[8];
    slot_pseudo(slot_index, pseudo, sizeof(pseudo));
    std::snprintf(title, sizeof(title), "%s unassigned", pseudo);
  }
  add_text(out, 3, 2, kGridTitleSize, kColorLabel, title);

  const char* word = bound ? freshness_word(status.freshness) : "UNASSIGNED";
  const uint16_t word_color =
      bound ? freshness_color(status.freshness) : kColorMuted;
  const int16_t word_w =
      static_cast<int16_t>(6 * kGridTitleSize * std::strlen(word));
  add_text(out, static_cast<int16_t>(kScreenWidth - 3 - word_w), 2,
           kGridTitleSize, word_color, word);
  add_rect(out, 3, 11, static_cast<int16_t>(kScreenWidth - 6), 1, kColorMuted);

  // Primary value: pressure, large. The word unavailable stays small.
  // Values come from the last measurement, not the last frame.
  if (status.has_measurement && status.last_measurement.has_pressure) {
    char value[36];
    std::snprintf(value, sizeof(value), "%.2f bar",
                  static_cast<double>(status.last_measurement.pressure_bar));
    add_text(out, 3, 16, kDetailValueSize,
             status.freshness == Freshness::fresh ? kColorLabel : kColorStale,
             value);
  } else {
    add_text(out, 3, 20, kGridTitleSize, kColorMuted, "pressure unavailable");
  }

  // Secondary: temperature and battery, words when absent.
  char second[36];
  if (status.has_measurement && status.last_measurement.has_temperature) {
    std::snprintf(second, sizeof(second), "%.1f C",
                  static_cast<double>(status.last_measurement.temperature_c));
  } else {
    std::snprintf(second, sizeof(second), "temp unavailable");
  }
  add_text(out, 3, 46, kDetailSecondSize, kColorLabel, second);
  char third[36];
  if (status.has_measurement && status.last_measurement.has_battery) {
    std::snprintf(third, sizeof(third), "%.2f V",
                  static_cast<double>(status.last_measurement.battery_volts));
  } else {
    std::snprintf(third, sizeof(third), "batt unavailable");
  }
  const int16_t third_x = static_cast<int16_t>(
      3 + 6 * kDetailSecondSize * std::strlen(second) + 12);
  add_text(out, third_x, 46, kDetailSecondSize, kColorLabel, third);

  // Ages: measurement age and packet age as separate labelled values.
  char meas[8];
  char pkt[8];
  format_age(status.has_measurement ? status.measurement_age_ms : kNeverAge,
             meas, sizeof(meas));
  format_age(status.heard_age_ms, pkt, sizeof(pkt));
  char meas_line[36];
  std::snprintf(meas_line, sizeof(meas_line), "measured %s ago", meas);
  add_text(out, 3, 68, kGridTitleSize, kColorMuted, meas_line);
  char pkt_line[36];
  std::snprintf(pkt_line, sizeof(pkt_line), "packet %s ago", pkt);
  add_text(out, 3, 78, kGridTitleSize, kColorMuted, pkt_line);

  // Signal: a labelled hint with the explicit not-identity words.
  const int16_t rssi = status.last.frame.rssi_dbm;
  char signal[36];
  if (rssi != 0) {
    std::snprintf(signal, sizeof(signal), "signal %ddBm hint not identity",
                  static_cast<int>(rssi));
  } else {
    std::snprintf(signal, sizeof(signal), "signal unknown hint not identity");
  }
  add_text(out, 3, 88, kGridTitleSize, kColorMuted, signal);

  // Verified activity counters.
  const ActivityCounters& activity = slot->activity();
  char counters1[64];
  std::snprintf(counters1, sizeof(counters1), "adverts %lu sleep %lu",
                static_cast<unsigned long>(activity.advertisement_count),
                static_cast<unsigned long>(activity.sleep_count));
  add_text(out, 3, 100, kGridTitleSize, kColorMuted, counters1);
  char counters2[64];
  std::snprintf(counters2, sizeof(counters2), "awake %lu rejected %lu",
                static_cast<unsigned long>(activity.awake_count),
                static_cast<unsigned long>(activity.rejected_count));
  add_text(out, 3, 110, kGridTitleSize, kColorMuted, counters2);

  add_text(out, 3, 124, kGridTitleSize, kColorMuted, "console: detail off");
}

}  // namespace tpms
