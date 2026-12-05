// TPMS display layout composer — implementation of the display.h contract
// (journey IA v2: DISCOVER -> ASSIGN -> WHEEL -> COMPARE -> DIAG).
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
  op.color = color;
  op.text_size = size;
  // Bound the text to the op's own buffer FIRST, then size the op from
  // what will actually be drawn, so bounds tests reflect reality.
  size_t n = std::strlen(text);
  if (n > sizeof(op.text) - 1) {
    n = sizeof(op.text) - 1;
  }
  std::memcpy(op.text, text, n);
  op.text[n] = '\0';
  op.w = static_cast<int16_t>(6 * size * n);
  op.h = static_cast<int16_t>(8 * size);
}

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

void slot_pseudo(uint8_t slot_index, char* out, size_t cap) {
  std::snprintf(out, cap, "S%u", static_cast<unsigned>(slot_index));
}

// Shared footer: the controls of the current screen, always visible.
// Glyph cell is 8*size px tall; y=126 keeps the size-1 line inside the
// 135px display (126+8=134) — verified by the bounds test.
void add_footer(DrawList* out, const char* controls) {
  add_rect(out, 3, 124, static_cast<int16_t>(kScreenWidth - 6), 1,
           kColorMuted);
  add_text(out, 3, 126, kGridTitleSize, kColorMuted, controls);
}

}  // namespace

void add_signal_bars(DrawList* list, int16_t x, int16_t y, int16_t rssi_dbm) {
  // Four monotonic bars: heights 2, 4, 6, 8 px. Stronger signal lights
  // more bars. A HINT ONLY: never identity, always paired with the word.
  int filled = 1;
  if (rssi_dbm == 0) {
    filled = 0;  // unknown signal: no bars, the dBm word says unknown
  } else if (rssi_dbm >= -55) {
    filled = 4;
  } else if (rssi_dbm >= -65) {
    filled = 3;
  } else if (rssi_dbm >= -75) {
    filled = 2;
  }
  const int16_t heights[4] = {2, 4, 6, 8};
  for (int i = 0; i < 4; ++i) {
    const int16_t h = heights[i];
    const int16_t bx = static_cast<int16_t>(x + i * 3);
    const int16_t by = static_cast<int16_t>(y + 8 - h);
    add_rect(list, bx, by, 2, h,
             i < filled ? kColorLabel : kColorMuted);
  }
}

void add_pending_banner(const WheelAssignment& wheels, DrawList* out) {
  // Occupies y=115..125, above the footer line at 126 — never overlaps it.
  const int16_t y = 115;
  char banner[36];
  if (wheels.pending_is_clear()) {
    std::snprintf(banner, sizeof(banner), "clear all? enter=confirm esc=cancel");
  } else {
    char pseudo[8];
    slot_pseudo(wheels.pending_slot(), pseudo, sizeof(pseudo));
    std::snprintf(banner, sizeof(banner), "%s=%s? enter=confirm esc=cancel",
                  wheel_name(wheels.pending_wheel()), pseudo);
  }
  add_rect(out, 0, y, kScreenWidth, 10, kColorBannerBg);
  add_text(out, 3, static_cast<int16_t>(y + 1), kGridTitleSize,
           kColorBannerText, banner);
}

void add_release_banner(uint8_t slot, DrawList* out) {
  // Staged slot release (operator-controlled candidate management): same
  // inverted banner geometry as the assignment banner.
  const int16_t y = 115;
  char banner[40];
  char pseudo[8];
  slot_pseudo(slot, pseudo, sizeof(pseudo));
  std::snprintf(banner, sizeof(banner), "release %s? enter=conf esc=cancel",
                pseudo);
  add_rect(out, 0, y, kScreenWidth, 10, kColorBannerBg);
  add_text(out, 3, static_cast<int16_t>(y + 1), kGridTitleSize,
           kColorBannerText, banner);
}

void compose_discover(const SensorSlot* const* rows,
                      const uint8_t* row_indices, uint8_t row_count,
                      const WheelAssignment& wheels, uint8_t selected,
                      uint8_t strongest, uint32_t now_ms, DrawList* out) {
  out->count = 0;
  add_rect(out, 0, 0, kScreenWidth, kScreenHeight, kColorBg);

  add_text(out, 3, 2, kGridTitleSize, kColorLabel, "DISCOVER");
  add_text(out, 66, 2, kGridTitleSize, kColorMuted, "passive scan");
  char count[16];
  std::snprintf(count, sizeof(count), "%u sensors",
                static_cast<unsigned>(row_count));
  const int16_t cw = static_cast<int16_t>(6 * std::strlen(count));
  add_text(out, static_cast<int16_t>(kScreenWidth - 3 - cw), 2, kGridTitleSize,
           kColorMuted, count);
  add_rect(out, 3, 11, static_cast<int16_t>(kScreenWidth - 6), 1, kColorMuted);

  if (row_count == 0) {
    add_text(out, 3, 30, kGridTitleSize, kColorMissing, "no sensors yet");
    add_text(out, 3, 42, kGridTitleSize, kColorMuted,
             "sleep-only traffic may be all these");
    add_text(out, 3, 54, kGridTitleSize, kColorMuted, "sensors ever emit");
    add_footer(out, "enter=no-op c=cmp x=diag u=undo");
    return;
  }

  // Scrolling window: the selected row stays visible (stable list, never
  // signal-sorted; the strongest row carries a marker instead). An
  // out-of-range selection (kNoCursor) shows the top of the list.
  const uint8_t sel = selected < row_count ? selected : 0;
  const uint8_t start =
      row_count <= kDiscoverVisibleRows
          ? 0
          : (sel >= kDiscoverVisibleRows
                 ? static_cast<uint8_t>(sel - kDiscoverVisibleRows + 1)
                 : 0);
  const uint8_t visible =
      static_cast<uint8_t>(row_count - start < kDiscoverVisibleRows
                               ? row_count - start
                               : kDiscoverVisibleRows);
  for (uint8_t p = 0; p < visible; ++p) {
    const uint8_t list_pos = static_cast<uint8_t>(start + p);
    const uint8_t registry_index = row_indices[list_pos];
    const int16_t y =
        static_cast<int16_t>(kDiscoverFirstRowY + p * kDiscoverRowStride);
    const bool is_sel = list_pos == selected;
    if (is_sel) {
      add_rect(out, 0, static_cast<int16_t>(y - 2), kScreenWidth,
               static_cast<int16_t>(kDiscoverRowStride - 4), kColorBannerBg);
    }
    const uint16_t name_color = is_sel ? kColorBannerText : kColorLabel;
    const uint16_t meta_color = is_sel ? kColorBannerText : kColorMuted;

    // Primary line (kDiscoverRowSize, 16px tall): name, marker, signal
    // hint, state word and the operator-bound wheel word. The signal
    // stays a size-1 hint (bars + dBm word) vertically centered in the
    // row; ages sit on the size-1 meta line 18px below.
    char name[10];
    slot_pseudo(registry_index, name, sizeof(name));
    add_text(out, 5, y, kDiscoverRowSize, name_color, name);

    // Strongest nearby marker: presentation only, order never changes.
    if (list_pos == strongest) {
      add_text(out, 46, y, kDiscoverRowSize,
               is_sel ? kColorBannerText : kColorFresh, "*");
    }

    const SensorSlot::Status st = rows[list_pos]->status(now_ms);
    // Bars and dBm are centred in the 16px line (y+4..y+12).
    add_signal_bars(out, 62, static_cast<int16_t>(y + 4),
                    st.last.frame.rssi_dbm);
    char sig[12];
    if (st.last.frame.rssi_dbm != 0) {
      std::snprintf(sig, sizeof(sig), "%ddBm", static_cast<int>(st.last.frame.rssi_dbm));
    } else {
      std::snprintf(sig, sizeof(sig), "sig ?");
    }
    add_text(out, 78, static_cast<int16_t>(y + 4), kGridTitleSize, meta_color,
             sig);

    const Wheel wheel = wheels.wheel_of(registry_index);
    if (wheel != Wheel::unassigned) {
      // Operator-made fact, never an inference (RC1): bound rows carry
      // their wheel word; unbound rows never do.
      const int16_t wx =
          static_cast<int16_t>(kScreenWidth - 3 - 6 * kDiscoverRowSize * 2);
      add_text(out, wx, y, kDiscoverRowSize,
               is_sel ? kColorBannerText : kColorLabel, wheel_name(wheel));
    }

    const char* word = freshness_word(st.freshness);
    const uint16_t word_color =
        is_sel ? kColorBannerText : freshness_color(st.freshness);
    const int16_t word_w =
        static_cast<int16_t>(6 * kDiscoverRowSize * std::strlen(word));
    const int16_t word_x = static_cast<int16_t>(
        kScreenWidth - 3 - word_w -
        (wheel != Wheel::unassigned ? 6 * kDiscoverRowSize * 2 + 8 : 0));
    add_text(out, word_x, y, kDiscoverRowSize, word_color, word);

    char meas[8];
    char pkt[8];
    format_age(st.has_measurement ? st.measurement_age_ms : kNeverAge, meas,
               sizeof(meas));
    format_age(st.heard_age_ms, pkt, sizeof(pkt));
    char ages[36];
    if (st.has_measurement) {
      std::snprintf(ages, sizeof(ages), "meas %s pkt %s", meas, pkt);
    } else {
      std::snprintf(ages, sizeof(ages), "no meas pkt %s", pkt);
    }
    add_text(out, 78, static_cast<int16_t>(y + 18), kGridTitleSize, meta_color,
             ages);
  }
  if (row_count > static_cast<uint8_t>(start + visible)) {
    char more[16];
    std::snprintf(more, sizeof(more), "%u MORE",
                  static_cast<unsigned>(row_count - start - visible));
    add_text(out, 5,
             static_cast<int16_t>(kDiscoverFirstRowY +
                                  visible * kDiscoverRowStride),
             kGridTitleSize, kColorMissing, more);
  }

  add_footer(out, "up/dn=browse enter=sel r=free");
}

void compose_assign(const SensorSlot* const* rows, const uint8_t* row_indices,
                    uint8_t row_count, uint8_t candidate, uint8_t wheel_cursor,
                    uint32_t now_ms, DrawList* out) {
  out->count = 0;
  add_rect(out, 0, 0, kScreenWidth, kScreenHeight, kColorBg);
  (void)now_ms;

  char title[36];
  char pseudo[8];
  const uint8_t candidate_index =
      candidate < row_count ? row_indices[candidate] : kNoRegistryIndex;
  slot_pseudo(candidate_index, pseudo, sizeof(pseudo));
  std::snprintf(title, sizeof(title), "ASSIGN %s to which wheel?", pseudo);
  add_text(out, 3, 2, kGridTitleSize, kColorLabel, title);
  add_rect(out, 3, 11, static_cast<int16_t>(kScreenWidth - 6), 1, kColorMuted);

  // The candidate's signal, repeated as a hint with the not-identity words.
  if (rows != nullptr && candidate < row_count) {
    const SensorSlot::Status st = rows[candidate]->status(now_ms);
    add_signal_bars(out, 3, 16, st.last.frame.rssi_dbm);
    char sig[36];
    if (st.last.frame.rssi_dbm != 0) {
      std::snprintf(sig, sizeof(sig), "%ddBm hint: not identity",
                    static_cast<int>(st.last.frame.rssi_dbm));
    } else {
      std::snprintf(sig, sizeof(sig), "signal unknown: not identity");
    }
    add_text(out, 20, 16, kGridTitleSize, kColorMuted, sig);
  }

  // Car glyph, front at top. Wheels: FL FR on top, RL RR below.
  add_text(out, 3, 30, kGridTitleSize, kColorMuted, "FRONT");
  add_rect(out, 104, 28, 32, 78, kColorMuted);           // body
  add_rect(out, 116, 24, 8, 4, kColorMuted);             // windscreen mark
  const struct {
    uint8_t wheel;
    int16_t x;
    int16_t y;
  } pos[4] = {{0, 84, 32}, {1, 140, 32}, {2, 84, 82}, {3, 140, 82}};
  const Wheel order[kWheelCount] = {
      Wheel::front_left, Wheel::front_right, Wheel::rear_left,
      Wheel::rear_right};
  for (const auto& p : pos) {
    const bool is_cursor = p.wheel == wheel_cursor;
    if (is_cursor) {
      add_rect(out, p.x, p.y, 18, 14, kColorBannerBg);
      add_text(out, static_cast<int16_t>(p.x + 2),
               static_cast<int16_t>(p.y + 3), kGridTitleSize,
               kColorBannerText, wheel_name(order[p.wheel]));
    } else {
      add_frame(out, p.x, p.y, 18, 14, kColorLabel);
      add_text(out, static_cast<int16_t>(p.x + 2),
               static_cast<int16_t>(p.y + 3), kGridTitleSize, kColorLabel,
               wheel_name(order[p.wheel]));
    }
  }

  add_footer(out, "arrows=wheel enter=stage esc=cancel");
  if (wheel_cursor < kWheelCount) {
    // Space for the not-identity reminder beside the glyph.
    add_text(out, 3, 100, kGridTitleSize, kColorMuted,
             "strongest signal is not");
    add_text(out, 3, 110, kGridTitleSize, kColorMuted, "proof of position");
  }
}

void compose_wheel(const SensorSlot* const* rows, const uint8_t* row_indices,
                   uint8_t row_count, const WheelAssignment& wheels,
                   uint8_t position, uint32_t now_ms, DrawList* out) {
  out->count = 0;
  add_rect(out, 0, 0, kScreenWidth, kScreenHeight, kColorBg);
  if (position >= row_count) {
    add_text(out, 3, 2, kGridTitleSize, kColorMuted, "no such sensor");
    add_footer(out, "esc=back");
    return;
  }

  const SensorSlot* slot = rows[position];
  const SensorSlot::Status status = slot->status(now_ms);
  const Wheel wheel =
      wheels.wheel_of(row_indices[position]);  // bindings address indices
  const bool bound = wheel != Wheel::unassigned;

  char title[36];
  if (bound) {
    std::snprintf(title, sizeof(title), "%s %s", wheel_name(wheel),
                  wheel == Wheel::front_left ? "FRONT LEFT"
                  : wheel == Wheel::front_right ? "FRONT RIGHT"
                  : wheel == Wheel::rear_left   ? "REAR LEFT"
                                                 : "REAR RIGHT");
  } else {
    char pseudo[8];
    slot_pseudo(row_indices[position], pseudo, sizeof(pseudo));
    std::snprintf(title, sizeof(title), "%s unassigned", pseudo);
  }
  add_text(out, 3, 2, kGridTitleSize, kColorLabel, title);
  const char* word = freshness_word(status.freshness);
  const uint16_t word_color = freshness_color(status.freshness);
  const int16_t ww = static_cast<int16_t>(6 * std::strlen(word));
  add_text(out, static_cast<int16_t>(kScreenWidth - 3 - ww), 2, kGridTitleSize,
           word_color, word);
  add_rect(out, 3, 11, static_cast<int16_t>(kScreenWidth - 6), 1, kColorMuted);
  // State strip: the wheel's state is glanceable before any reading.
  add_rect(out, 0, 13, kScreenWidth, 2, freshness_color(status.freshness));

  // Primary value: tyre battery voltage, large (the brief's outcome).
  if (status.has_measurement && status.last_measurement.has_battery) {
    char value[36];
    std::snprintf(value, sizeof(value), "%.2fV",
                  static_cast<double>(status.last_measurement.battery_volts));
    add_text(out, 3, 16, kDetailValueSize,
             status.freshness == Freshness::fresh ? kColorLabel : kColorStale,
             value);
  } else {
    add_text(out, 3, 20, kGridTitleSize, kColorMissing, "battery unavailable");
  }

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
  add_text(out, static_cast<int16_t>(3 + second_w + 12), 46, third_size,
           kColorLabel, third);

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

  const int16_t rssi = status.last.frame.rssi_dbm;
  char signal[36];
  if (rssi != 0) {
    std::snprintf(signal, sizeof(signal), "signal %ddBm hint not identity",
                  static_cast<int>(rssi));
  } else {
    std::snprintf(signal, sizeof(signal), "signal unknown hint not identity");
  }
  add_signal_bars(out, 3, 88, rssi);
  add_text(out, 20, 88, kGridTitleSize, kColorMuted, signal);

  const ActivityCounters& activity = slot->activity();
  char counters[64];
  std::snprintf(counters, sizeof(counters), "adverts %lu sleep %lu awake %lu",
                static_cast<unsigned long>(activity.advertisement_count),
                static_cast<unsigned long>(activity.sleep_count),
                static_cast<unsigned long>(activity.awake_count));
  add_text(out, 3, 104, kGridTitleSize, kColorMuted, counters);

  add_footer(out, "up/dn=wheel esc=back u=undo");
}

void compose_compare(const SensorSlot* const* rows, const uint8_t* row_indices,
                     uint8_t row_count, const WheelAssignment& wheels,
                     uint8_t cursor_quadrant, uint32_t now_ms, DrawList* out) {
  out->count = 0;
  add_rect(out, 0, 0, kScreenWidth, kScreenHeight, kColorBg);

  char header[36];
  std::snprintf(header, sizeof(header), "COMPARE  %u/4 wheels bound",
                static_cast<unsigned>(wheels.assigned_count()));
  add_text(out, 3, 2, kGridTitleSize, kColorLabel, header);
  add_text(out, 200, 2, kGridTitleSize, kColorMuted, "FRONT");
  add_rect(out, 3, 11, static_cast<int16_t>(kScreenWidth - 6), 1, kColorMuted);

  const Wheel order[kWheelCount] = {
      Wheel::front_left, Wheel::front_right, Wheel::rear_left,
      Wheel::rear_right};
  for (uint8_t q = 0; q < kWheelCount; ++q) {
    const int16_t cx = static_cast<int16_t>(4 + (q % 2) * 117);
    const int16_t cy = static_cast<int16_t>(15 + (q / 2) * 56);
    const bool is_cursor = q == cursor_quadrant;
    const uint8_t index = wheels.slot_of(order[q]);
    uint8_t slot = kNoRegistryIndex;
    for (uint8_t p = 0; index != kNoSlot && p < row_count; ++p) {
      if (row_indices[p] == index) {
        slot = p;
        break;
      }
    }
    const bool bound = slot != kNoRegistryIndex;

    // Cell frame: bright when cursor, muted otherwise; a 3px state strip
    // on the top edge makes each wheel's state glanceable.
    add_frame(out, cx, cy, 115, 54, is_cursor ? kColorLabel : kColorMuted);
    const SensorSlot::Status st_bound =
        bound ? rows[slot]->status(now_ms) : SensorSlot::Status{};
    const uint16_t state_strip =
        bound ? freshness_color(st_bound.freshness) : kColorMissing;
    add_rect(out, static_cast<int16_t>(cx + 1), static_cast<int16_t>(cy + 1),
             113, 3, state_strip);
    add_text(out, static_cast<int16_t>(cx + 3),
             static_cast<int16_t>(cy + 8), kGridTitleSize, kColorLabel,
             wheel_name(order[q]));

    if (!bound) {
      // Unassigned wheel: empty outline + the word. NEVER a pseudonym —
      // a candidate sensor never borrows a wheel position (v2 fix).
      add_text(out, static_cast<int16_t>(cx + 3),
               static_cast<int16_t>(cy + 18), kGridTitleSize, kColorMissing,
               "unassigned");
      add_text(out, static_cast<int16_t>(cx + 3),
               static_cast<int16_t>(cy + 30), kGridTitleSize, kColorMuted,
               "no reading");
      continue;
    }

    const SensorSlot::Status st = rows[slot]->status(now_ms);
    const char* word = freshness_word(st.freshness);
    const int16_t ww = static_cast<int16_t>(6 * std::strlen(word));
    add_text(out, static_cast<int16_t>(cx + 115 - 3 - ww),
             static_cast<int16_t>(cy + 8), kGridTitleSize,
             freshness_color(st.freshness), word);

    // Voltage primary in the cell; the word unavailable stays small.
    if (st.has_measurement && st.last_measurement.has_battery) {
      char value[36];
      std::snprintf(value, sizeof(value), "%.2fV",
                    static_cast<double>(st.last_measurement.battery_volts));
      add_text(out, static_cast<int16_t>(cx + 3),
               static_cast<int16_t>(cy + 18), kGridValueSize,
               st.freshness == Freshness::fresh ? kColorLabel : kColorStale,
               value);
    } else {
      add_text(out, static_cast<int16_t>(cx + 3),
               static_cast<int16_t>(cy + 19), kGridTitleSize, kColorMissing,
               "battery unavailable");
    }

    char second[36];
    if (st.has_measurement && st.last_measurement.has_pressure) {
      std::snprintf(second, sizeof(second), "%.2fbar %.1fC",
                    static_cast<double>(st.last_measurement.pressure_bar),
                    static_cast<double>(st.last_measurement.temperature_c));
    } else {
      std::snprintf(second, sizeof(second), "pressure unavailable");
    }
    add_text(out, static_cast<int16_t>(cx + 3),
             static_cast<int16_t>(cy + 36), kGridTitleSize, kColorMuted,
             second);

    char meas[8];
    char pkt[8];
    format_age(st.has_measurement ? st.measurement_age_ms : kNeverAge, meas,
               sizeof(meas));
    format_age(st.heard_age_ms, pkt, sizeof(pkt));
    char ages[36];
    std::snprintf(ages, sizeof(ages), "meas %s pkt %s", meas, pkt);
    add_text(out, static_cast<int16_t>(cx + 3),
             static_cast<int16_t>(cy + 45), kGridTitleSize, kColorMuted, ages);
  }

  add_footer(out, "arrows=wheel enter=view esc=dsc");
}

void compose_diag(bool session_enabled, bool keyboard_present, DrawList* out) {
  out->count = 0;
  add_rect(out, 0, 0, kScreenWidth, kScreenHeight, kColorBg);

  add_text(out, 3, 2, kGridTitleSize, kColorLabel, "DIAG  advanced");
  add_rect(out, 3, 11, static_cast<int16_t>(kScreenWidth - 6), 1, kColorMuted);

  add_text(out, 3, 18, kGridTitleSize, kColorMuted, "session:");
  add_text(out, 60, 18, kGridTitleSize,
           session_enabled ? kColorStale : kColorMuted,
           session_enabled ? "enabled (bounded)" : "disabled (console: diag on)");
  add_text(out, 3, 30, kGridTitleSize, kColorMuted, "radio step:");
  add_text(out, 78, 30, kGridTitleSize, kColorStale, "NOT IMPLEMENTED");
  add_text(out, 3, 42, kGridTitleSize, kColorMuted, "result:");
  add_text(out, 54, 42, kGridTitleSize, kColorMissing,
           "unavailable by design");
  add_text(out, 3, 54, kGridTitleSize, kColorMuted, "keyboard:");
  add_text(out, 66, 54, kGridTitleSize,
           keyboard_present ? kColorMuted : kColorStale,
           keyboard_present ? "present (driver unverified)"
                            : "absent (driver unverified)");

  add_rect(out, 3, 70, static_cast<int16_t>(kScreenWidth - 6), 30,
           kColorBg);
  add_frame(out, 3, 70, static_cast<int16_t>(kScreenWidth - 6), 30,
           kColorMuted);
  add_text(out, 8, 74, kGridTitleSize, kColorMuted,
           "no connection is attempted.");
  add_text(out, 8, 84, kGridTitleSize, kColorMuted,
           "read-only; enabling needs the");
  add_text(out, 8, 94, kGridTitleSize, kColorMuted,
           "serial console at the device.");

  add_footer(out, "esc=back");
}

}  // namespace tpms
