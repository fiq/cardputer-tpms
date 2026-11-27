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

// 1px outline frame (four thin rects) around a cell.
void add_frame(DrawList* list, int16_t x, int16_t y, int16_t w, int16_t h,
               uint16_t color) {
  add_rect(list, x, y, w, 1, color);
  add_rect(list, x, static_cast<int16_t>(y + h - 1), w, 1, color);
  add_rect(list, x, y, 1, h, color);
  add_rect(list, static_cast<int16_t>(x + w - 1), y, 1, h, color);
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

// One grid quadrant. The wheel position is always the explicit title.
// Voltage is the primary value (brief); pressure and temperature are the
// secondary line. Values come from the last measurement, not the last
// frame, and any absent field is a word, never a zero.
void render_cell(const SensorSlot* slot, bool bound, uint8_t slot_index,
                 Wheel wheel, uint32_t now_ms, const Cell& cell,
                 DrawList* out) {
  const int16_t pad = 4;
  const int16_t tx = static_cast<int16_t>(cell.x + pad);
  const int16_t right = static_cast<int16_t>(cell.x + cell.w - pad);

  // Title row: the wheel position word, always explicit, always first.
  add_text(out, tx, static_cast<int16_t>(cell.y + 2), kGridTitleSize,
           kColorLabel, wheel_name(wheel));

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
        static_cast<int16_t>(tx + 6 * kGridTitleSize * std::strlen(wheel_name(wheel)) + 6);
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

  // Primary value: tyre battery voltage, large when it exists; the word
  // unavailable stays small so it can never masquerade as a number.
  const bool measured = status.has_measurement;
  char value[36];
  if (measured && status.last_measurement.has_battery) {
    std::snprintf(value, sizeof(value), "%.2fV",
                  static_cast<double>(status.last_measurement.battery_volts));
    add_text(out, tx, static_cast<int16_t>(cell.y + 13), kGridValueSize,
             status.freshness == Freshness::fresh ? kColorLabel : kColorStale,
             value);
  } else {
    add_text(out, tx, static_cast<int16_t>(cell.y + 13), kGridTitleSize,
             kColorMuted, "battery unavailable");
  }

  // Secondary line: pressure and temperature, words when absent.
  char second[36];
  if (measured && status.last_measurement.has_pressure &&
      status.last_measurement.has_temperature) {
    std::snprintf(second, sizeof(second), "%.2fbar %.1fC",
                  static_cast<double>(status.last_measurement.pressure_bar),
                  static_cast<double>(status.last_measurement.temperature_c));
  } else if (measured && status.last_measurement.has_pressure) {
    std::snprintf(second, sizeof(second), "%.2fbar temp unavail",
                  static_cast<double>(status.last_measurement.pressure_bar));
  } else {
    std::snprintf(second, sizeof(second), "pressure unavailable");
  }
  add_text(out, tx, static_cast<int16_t>(cell.y + 32), kGridTitleSize,
           kColorMuted, second);

  // Ages: measurement age and packet age are separate labelled values.
  char meas[8];
  char pkt[8];
  format_age(measured ? status.measurement_age_ms : kNeverAge, meas,
             sizeof(meas));
  format_age(status.heard_age_ms, pkt, sizeof(pkt));
  char ages[36];
  if (measured) {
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

// Footer banner while a binding is staged: high contrast, worded, with the
// controls that resolve it.
void add_pending_banner(const WheelAssignment& wheels, DrawList* out) {
  const int16_t footer_y = static_cast<int16_t>(kScreenHeight - 9);
  char banner[36];
  if (wheels.pending_is_clear()) {
    std::snprintf(banner, sizeof(banner),
                   "clear all? enter=confirm esc=cancel");
  } else {
    char pseudo[8];
    slot_pseudo(wheels.pending_slot(), pseudo, sizeof(pseudo));
    std::snprintf(banner, sizeof(banner), "%s=%s? enter=confirm esc=cancel",
                  wheel_name(wheels.pending_wheel()), pseudo);
  }
  add_rect(out, 0, footer_y, kScreenWidth, 9, kColorBannerBg);
  add_text(out, 3, static_cast<int16_t>(footer_y + 1), kGridTitleSize,
           kColorBannerText, banner);
}

}  // namespace

void compose_grid(const SensorSlot* const* slots, uint8_t assigned_count,
                  const WheelAssignment& wheels, uint8_t cursor_quadrant,
                  uint32_t now_ms, DrawList* out) {
  out->count = 0;
  add_rect(out, 0, 0, kScreenWidth, kScreenHeight, kColorBg);

  // Quadrant geometry: 2x2 cells of 120x62.
  const Wheel wheel_order[kWheelCount] = {
      Wheel::front_left, Wheel::front_right, Wheel::rear_left,
      Wheel::rear_right};
  for (uint8_t q = 0; q < kWheelCount; ++q) {
    const Cell cell = {static_cast<int16_t>((q % 2) * 120),
                       static_cast<int16_t>((q / 2) * 62), 120, 62};
    const uint8_t slot = quadrant_slot(q, wheels, assigned_count);
    if (q == cursor_quadrant) {
      add_frame(out, cell.x, cell.y, cell.w, cell.h, kColorLabel);
    }
    if (slot == kNoSlot) {
      render_cell(nullptr, false, kNoSlot, wheel_order[q], now_ms, cell, out);
      continue;
    }
    const bool bound = wheels.wheel_of(slot) == wheel_order[q];
    render_cell(slots[slot], bound, slot, wheel_order[q], now_ms, cell, out);
  }

  // Footer: staged-assignment banner (inverted, high contrast) or the
  // wheel summary plus the always-visible controls.
  if (wheels.has_pending()) {
    add_pending_banner(wheels, out);
    return;
  }
  const int16_t footer_y = static_cast<int16_t>(kScreenHeight - 9);
  char footer[36];
  std::snprintf(footer, sizeof(footer), "%u/4 a=assign enter=detail u=undo",
                static_cast<unsigned>(wheels.assigned_count()));
  add_text(out, 3, static_cast<int16_t>(footer_y + 1), kGridTitleSize,
           kColorMuted, footer);
}

void compose_assign(const SensorSlot* const* slots, uint8_t assigned_count,
                    const WheelAssignment& wheels, uint8_t quadrant,
                    uint8_t candidate_row, uint32_t now_ms, DrawList* out) {
  out->count = 0;
  add_rect(out, 0, 0, kScreenWidth, kScreenHeight, kColorBg);

  // Title: which wheel position is being assigned.
  char title[36];
  std::snprintf(title, sizeof(title), "ASSIGN %s", wheel_name(
      quadrant < kWheelCount ? static_cast<Wheel>(quadrant + 1)
                             : Wheel::unassigned));
  add_text(out, 3, 2, kGridTitleSize, kColorLabel, title);
  add_rect(out, 3, 11, static_cast<int16_t>(kScreenWidth - 6), 1, kColorMuted);

  // Candidate rows: one per seen sensor, slot order (never signal order).
  // The selected row is inverted so the choice is unmistakable.
  for (uint8_t s = 0; s < kWheelCount; ++s) {
    const int16_t y = static_cast<int16_t>(14 + s * 14);
    if (s >= assigned_count) {
      if (s == candidate_row) {
        add_rect(out, 0, static_cast<int16_t>(y - 2), kScreenWidth, 13,
                 kColorBannerBg);
        add_text(out, 3, y, kGridTitleSize, kColorBannerText, "no sensor");
      }
      continue;
    }
    const SensorSlot::Status status = slots[s]->status(now_ms);
    const Wheel bound = wheels.wheel_of(s);
    const int16_t rssi = status.last.frame.rssi_dbm;
    char row[36];
    std::snprintf(row, sizeof(row), "S%u sig=%ddBm %s", static_cast<unsigned>(s),
                  static_cast<int>(rssi),
                  bound == Wheel::unassigned ? "unassigned" : wheel_name(bound));
    if (s == candidate_row) {
      add_rect(out, 0, static_cast<int16_t>(y - 2), kScreenWidth, 13,
               kColorBannerBg);
      add_text(out, 3, y, kGridTitleSize, kColorBannerText, row);
    } else {
      add_text(out, 3, y, kGridTitleSize, kColorLabel, row);
    }
  }

  // Controls and the not-identity words, always visible.
  add_text(out, 3, 74, kGridTitleSize, kColorMuted,
           "up/down=row enter=stage esc=cancel");
  add_text(out, 3, 84, kGridTitleSize, kColorMuted,
           "signal is a hint, not identity");
  add_text(out, 3, 94, kGridTitleSize, kColorMuted,
           "two enters confirm; u=undo after");

  if (wheels.has_pending()) {
    add_pending_banner(wheels, out);
  }
}

void compose_detail(const SensorSlot* const* slots, uint8_t assigned_count,
                    const WheelAssignment& wheels, uint8_t slot_index,
                    uint32_t now_ms, DrawList* out) {
  out->count = 0;
  add_rect(out, 0, 0, kScreenWidth, kScreenHeight, kColorBg);
  if (slot_index >= assigned_count || slot_index >= 4) {
    add_text(out, 3, 2, kGridTitleSize, kColorMuted, "no such slot");
    add_text(out, 3, 14, kGridTitleSize, kColorMuted, "esc=back");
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

  const char* word = freshness_word(status.freshness);
  const uint16_t word_color = freshness_color(status.freshness);
  const int16_t word_w =
      static_cast<int16_t>(6 * kGridTitleSize * std::strlen(word));
  add_text(out, static_cast<int16_t>(kScreenWidth - 3 - word_w), 2,
           kGridTitleSize, word_color, word);
  add_rect(out, 3, 11, static_cast<int16_t>(kScreenWidth - 6), 1, kColorMuted);

  // Primary value: tyre battery voltage, large (the brief's primary
  // outcome). The word unavailable stays small.
  if (status.has_measurement && status.last_measurement.has_battery) {
    char value[36];
    std::snprintf(value, sizeof(value), "%.2fV",
                  static_cast<double>(status.last_measurement.battery_volts));
    add_text(out, 3, 16, kDetailValueSize,
             status.freshness == Freshness::fresh ? kColorLabel : kColorStale,
             value);
  } else {
    add_text(out, 3, 20, kGridTitleSize, kColorMuted, "battery unavailable");
  }

  // Secondary: pressure and temperature, full unavailable words (smaller
  // size) when a field is absent — a word can never pose as a number.
  char second[36];
  uint8_t second_size = kDetailSecondSize;
  if (status.has_measurement && status.last_measurement.has_pressure) {
    std::snprintf(second, sizeof(second), "%.2f bar",
                  static_cast<double>(status.last_measurement.pressure_bar));
  } else {
    std::snprintf(second, sizeof(second), "pressure unavailable");
    second_size = kGridTitleSize;
  }
  const int16_t second_w =
      static_cast<int16_t>(6 * second_size * std::strlen(second));
  add_text(out, 3, 46, second_size, kColorLabel, second);
  char third[36];
  uint8_t third_size = kDetailSecondSize;
  if (status.has_measurement && status.last_measurement.has_temperature) {
    std::snprintf(third, sizeof(third), "%.1f C",
                  static_cast<double>(status.last_measurement.temperature_c));
  } else {
    std::snprintf(third, sizeof(third), "temp unavailable");
    third_size = kGridTitleSize;
  }
  const int16_t third_x = static_cast<int16_t>(3 + second_w + 12);
  add_text(out, third_x, 46, third_size, kColorLabel, third);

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

  // Always-visible controls.
  add_text(out, 3, 124, kGridTitleSize, kColorMuted,
           "up/down=slot esc=back u=undo");
}

}  // namespace tpms
