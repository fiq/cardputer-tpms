// Acceptance tests D1-D10 for display.h (journey IA v2): DISCOVER, ASSIGN,
// WHEEL, COMPARE and DIAG composers. Honesty rules pinned: no wheel words
// on DISCOVER, no candidate pseudonyms in COMPARE quadrants, words plus
// colours, unavailable as a word, separate ages, signal as hint only.
#include <cstdio>
#include <cstring>

#include "fixtures.h"
#include "harness.h"
#include "tpms/display.h"
#include "tpms/state.h"
#include "tpms/wheels.h"

using tpms_fixture::decode_payload;
using tpms_fixture::nominal_awake_payload;
using tpms_fixture::real_sleep_payload;

namespace {

// Identity row map (position p -> registry index p), matching the
// pre-registry listing semantics these tests were written against.
const uint8_t* row_idx(uint8_t n) {
  static uint8_t table[33];
  for (uint8_t i = 0; i < 33; ++i) {
    table[i] = i;
  }
  (void)n;
  return table;
}

tpms::WheelAssignment no_bindings;

tpms::SensorSlot measured_slot(uint8_t index, uint32_t measured_ms) {
  tpms::SensorSlot slot(index, tpms::SlotConfig{});
  slot.observe(decode_payload(nominal_awake_payload(), tpms::kDefaultProfile,
                              tpms::Source::advertisement, -61, measured_ms));
  return slot;
}

tpms::SensorSlot sleep_only_slot(uint8_t index, uint32_t heard_ms) {
  tpms::SensorSlot slot(index, tpms::SlotConfig{});
  slot.observe(decode_payload(real_sleep_payload(), tpms::kDefaultProfile,
                              tpms::Source::advertisement, -72, heard_ms));
  return slot;
}

const tpms::DrawOp* find_text(const tpms::DrawList& list, const char* needle) {
  for (size_t i = 0; i < list.count; ++i) {
    if (list.ops[i].kind == tpms::DrawKind::text &&
        std::strstr(list.ops[i].text, needle) != nullptr) {
      return &list.ops[i];
    }
  }
  return nullptr;
}

const tpms::DrawOp* find_rect(const tpms::DrawList* list, int16_t x, int16_t y,
                              int16_t w, int16_t h) {
  for (size_t i = 0; i < list->count; ++i) {
    const tpms::DrawOp& op = list->ops[i];
    if (op.kind == tpms::DrawKind::rect && op.x == x && op.y == y &&
        op.w == w && op.h == h) {
      return &list->ops[i];
    }
  }
  return nullptr;
}

bool contains_wheel_word(const tpms::DrawList& list) {
  return find_text(list, "FL") != nullptr || find_text(list, "FR") != nullptr ||
         find_text(list, "RL") != nullptr || find_text(list, "RR") != nullptr;
}

bool contains_pseudo(const tpms::DrawList& list) {
  return find_text(list, "S0") != nullptr || find_text(list, "S1") != nullptr ||
         find_text(list, "S2") != nullptr || find_text(list, "S3") != nullptr;
}

}  // namespace

TEST_CASE("host/display_discover_lists_candidates_without_wheel_words",
          display_discover) {
  // D1: DISCOVER shows candidates in stable slot order with state words and
  // signal hints — and NO wheel position anywhere (no false association).
  tpms::SensorSlot s0 = sleep_only_slot(0, 1000);
  tpms::SensorSlot s1 = sleep_only_slot(1, 1400);
  const tpms::SensorSlot* slots[2] = {&s0, &s1};

  tpms::DrawList list;
  tpms::compose_discover(slots, row_idx(2), 2, no_bindings, 1, tpms::kNoCursor, 2400, &list);
  CHECK(find_text(list, "DISCOVER") != nullptr);
  CHECK(find_text(list, "S0") != nullptr);
  CHECK(find_text(list, "S1") != nullptr);
  CHECK(find_text(list, "MISSING") != nullptr);
  // DISCOVER rows show signal as bars + a dBm number (a hint by contract);
  // the explicit "not identity" words live on the ASSIGN and WHEEL
  // screens and are asserted in D5 and D8.
  CHECK(find_text(list, "dBm") != nullptr);
  CHECK(!contains_wheel_word(list));
  // Rows in slot order: S0's op appears before S1's.
  size_t i0 = 0;
  size_t i1 = 0;
  for (size_t i = 0; i < list.count; ++i) {
    if (std::strstr(list.ops[i].text, "S0") != nullptr && i0 == 0) i0 = i;
    if (std::strstr(list.ops[i].text, "S1") != nullptr && i1 == 0) i1 = i;
  }
  CHECK(i0 < i1);
  return true;
}

TEST_CASE("host/display_discover_empty_state_words", display_discover_empty) {
  // D1b: the empty state says so in words; enter is documented as a no-op.
  tpms::DrawList list;
  tpms::compose_discover(nullptr, nullptr, 0, no_bindings, tpms::kNoCursor, tpms::kNoCursor, 1000, &list);
  CHECK(find_text(list, "no sensors yet") != nullptr);
  CHECK(find_text(list, "no-op") != nullptr);
  return true;
}

TEST_CASE("host/display_compare_titles_and_never_shows_candidates",
          display_compare) {
  // D2: COMPARE quadrants are titled by wheel position with a FRONT cue;
  // an unassigned quadrant carries the word unassigned and NEVER a
  // sensor pseudonym (the v1 false-association defect, closed).
  tpms::SensorSlot s0 = sleep_only_slot(0, 1000);
  const tpms::SensorSlot* slots[1] = {&s0};
  tpms::WheelAssignment wheels;
  CHECK(wheels.stage(tpms::Wheel::front_left, 0));
  CHECK(wheels.confirm());

  tpms::DrawList list;
  tpms::compose_compare(slots, row_idx(1), 1, wheels, 0, 2400, &list);
  CHECK(find_text(list, "COMPARE") != nullptr);
  CHECK(find_text(list, "FRONT") != nullptr);
  CHECK(find_text(list, "FL") != nullptr);
  CHECK(find_text(list, "FR") != nullptr);
  CHECK(find_text(list, "RL") != nullptr);
  CHECK(find_text(list, "RR") != nullptr);
  CHECK(find_text(list, "unassigned") != nullptr);
  CHECK(!contains_pseudo(list));  // no candidate ever borrows a wheel
  CHECK(find_text(list, "1/4") != nullptr);
  return true;
}

TEST_CASE("host/display_state_words_have_distinct_colours",
          display_state_colours) {
  // D3: fresh/stale/missing are words with pairwise-distinct colours.
  tpms::SensorSlot fresh = measured_slot(0, 600000);
  tpms::SensorSlot stale = measured_slot(1, 500);
  tpms::SensorSlot missing = sleep_only_slot(2, 600000);
  const tpms::SensorSlot* slots[3] = {&fresh, &stale, &missing};

  // fresh: measured 1s ago; stale: measured 600.5s ago; missing: sleep-only.
  // No row selected: selection inverts the row, which would hide the words'
  // own colours from this assertion.
  tpms::DrawList list;
  tpms::compose_discover(slots, row_idx(3), 3, no_bindings, tpms::kNoCursor, tpms::kNoCursor, 601000, &list);
  const tpms::DrawOp* word_fresh = find_text(list, "FRESH");
  const tpms::DrawOp* word_stale = find_text(list, "STALE");
  const tpms::DrawOp* word_missing = find_text(list, "MISSING");
  CHECK(word_fresh != nullptr);
  CHECK(word_stale != nullptr);
  CHECK(word_missing != nullptr);
  CHECK(word_fresh->color == tpms::kColorFresh);
  CHECK(word_stale->color == tpms::kColorStale);
  CHECK(word_missing->color == tpms::kColorMissing);
  CHECK(word_fresh->color != word_stale->color);
  CHECK(word_stale->color != word_missing->color);
  CHECK(word_fresh->color != word_missing->color);
  return true;
}

TEST_CASE("host/display_unavailable_is_a_word", display_unavailable_word) {
  // D4: a field the frame did not carry renders the word unavailable,
  // never a zero. Wheel view + compare cell.
  tpms::SensorSlot s0 = sleep_only_slot(0, 1000);
  const tpms::SensorSlot* slots[1] = {&s0};
  tpms::WheelAssignment wheels;
  CHECK(wheels.stage(tpms::Wheel::front_left, 0));
  CHECK(wheels.confirm());

  tpms::DrawList wheel;
  tpms::compose_wheel(slots, row_idx(1), 1, wheels, 0, 2000, &wheel);
  const tpms::DrawOp* battery = find_text(wheel, "battery");
  CHECK(battery != nullptr);
  CHECK(std::strstr(battery->text, "unavailable") != nullptr);
  const tpms::DrawOp* pressure = find_text(wheel, "pressure");
  CHECK(pressure != nullptr);
  CHECK(std::strstr(pressure->text, "unavailable") != nullptr);

  tpms::DrawList compare;
  tpms::compose_compare(slots, row_idx(1), 1, wheels, 0, 2000, &compare);
  const tpms::DrawOp* cell_battery = find_text(compare, "battery");
  CHECK(cell_battery != nullptr);
  CHECK(std::strstr(cell_battery->text, "unavailable") != nullptr);
  return true;
}

TEST_CASE("host/display_wheel_voltage_primary_and_large", display_wheel) {
  // D5: WHEEL renders tyre battery voltage at the largest type size with
  // pressure and temperature secondary, both ages labelled, signal hint
  // with the not-identity words.
  tpms::SensorSlot slot = measured_slot(0, 1000);
  slot.observe(decode_payload(real_sleep_payload(), tpms::kDefaultProfile,
                              tpms::Source::advertisement, -61, 2000));
  const tpms::SensorSlot* slots[1] = {&slot};
  tpms::WheelAssignment wheels;
  CHECK(wheels.stage(tpms::Wheel::front_left, 0));
  CHECK(wheels.confirm());

  tpms::DrawList list;
  tpms::compose_wheel(slots, row_idx(1), 1, wheels, 0, 3000, &list);
  const tpms::DrawOp* voltage = find_text(list, "3.05V");
  CHECK(voltage != nullptr);
  CHECK(voltage->text_size >= tpms::kDetailValueSize);
  const tpms::DrawOp* pressure = find_text(list, "2.90");
  CHECK(pressure != nullptr);
  CHECK(pressure->text_size < voltage->text_size);
  CHECK(find_text(list, "FL") != nullptr);
  CHECK(find_text(list, "measured 2s ago") != nullptr);
  CHECK(find_text(list, "packet 1s ago") != nullptr);
  const tpms::DrawOp* signal = find_text(list, "hint not identity");
  CHECK(signal != nullptr);
  return true;
}

TEST_CASE("host/display_pending_banner_words", display_pending_banner) {
  // D6: the staged banner names wheel + slot + the resolving keys.
  tpms::WheelAssignment wheels;
  CHECK(wheels.stage(tpms::Wheel::rear_right, 1));
  tpms::DrawList list;
  tpms::compose_discover(nullptr, nullptr, 0, no_bindings, tpms::kNoCursor, tpms::kNoCursor, 1000, &list);
  tpms::add_pending_banner(wheels, &list);
  const tpms::DrawOp* banner = find_text(list, "enter=confirm");
  CHECK(banner != nullptr);
  CHECK(std::strstr(banner->text, "RR") != nullptr);
  CHECK(std::strstr(banner->text, "S1") != nullptr);
  CHECK(std::strstr(banner->text, "esc=cancel") != nullptr);
  return true;
}

TEST_CASE("host/display_signal_bars_monotonic", display_signal_bars) {
  // D7: signal bars are four monotonic-height rects; stronger signal
  // lights more bars (a hint, always paired with the word).
  tpms::DrawList list{};
  tpms::add_signal_bars(&list, 0, 0, -50);
  CHECK(find_rect(&list, 0, 6, 2, 2) != nullptr);
  CHECK(find_rect(&list, 3, 4, 2, 4) != nullptr);
  CHECK(find_rect(&list, 6, 2, 2, 6) != nullptr);
  CHECK(find_rect(&list, 9, 0, 2, 8) != nullptr);
  const tpms::DrawOp* bright = find_rect(&list, 9, 0, 2, 8);
  CHECK(bright->color == tpms::kColorLabel);  // -50 dBm: all four lit

  tpms::DrawList weak{};
  tpms::add_signal_bars(&weak, 0, 0, -85);
  const tpms::DrawOp* only_one = find_rect(&weak, 0, 6, 2, 2);
  CHECK(only_one != nullptr);
  CHECK(only_one->color == tpms::kColorLabel);
  CHECK(find_rect(&weak, 3, 4, 2, 4) != nullptr);
  const tpms::DrawOp* unlit = find_rect(&weak, 3, 4, 2, 4);
  CHECK(unlit->color == tpms::kColorMuted);
  return true;
}

TEST_CASE("host/display_every_screen_shows_controls", display_controls) {
  // D8: every screen's footer names its controls as key=action words.
  tpms::SensorSlot s0 = sleep_only_slot(0, 1000);
  const tpms::SensorSlot* slots[1] = {&s0};
  tpms::WheelAssignment wheels;
  CHECK(wheels.stage(tpms::Wheel::front_left, 0));
  CHECK(wheels.confirm());

  tpms::DrawList discover;
  tpms::compose_discover(slots, row_idx(1), 1, no_bindings, 0, tpms::kNoCursor, 2000, &discover);
  CHECK(find_text(discover, "up/dn=browse") != nullptr);
  CHECK(find_text(discover, "enter=sel") != nullptr);
  CHECK(find_text(discover, "r=free") != nullptr);

  tpms::DrawList assign;
  tpms::compose_assign(slots, row_idx(1), 1, 0, 0, 2000, &assign);
  CHECK(find_text(assign, "arrows=wheel") != nullptr);
  CHECK(find_text(assign, "enter=stage") != nullptr);
  CHECK(find_text(assign, "esc=cancel") != nullptr);
  CHECK(find_text(assign, "not identity") != nullptr);

  tpms::DrawList compare;
  tpms::compose_compare(slots, row_idx(1), 1, wheels, 0, 2000, &compare);
  CHECK(find_text(compare, "arrows=wheel") != nullptr);
  CHECK(find_text(compare, "enter=view") != nullptr);

  tpms::DrawList wheel;
  tpms::compose_wheel(slots, row_idx(1), 1, wheels, 0, 2000, &wheel);
  CHECK(find_text(wheel, "esc=back") != nullptr);

  tpms::DrawList diag;
  tpms::compose_diag(false, true, &diag);
  CHECK(find_text(diag, "esc=back") != nullptr);
  return true;
}

TEST_CASE("host/display_ages_separate_labels", display_two_ages) {
  // D9: measurement age and packet age are separate labelled values.
  tpms::SensorSlot slot(0, tpms::SlotConfig{});
  slot.observe(decode_payload(nominal_awake_payload(), tpms::kDefaultProfile,
                              tpms::Source::advertisement, -61, 1000));
  slot.observe(decode_payload(real_sleep_payload(), tpms::kDefaultProfile,
                              tpms::Source::advertisement, -61, 5000));
  const tpms::SensorSlot* slots[1] = {&slot};

  tpms::DrawList discover;
  tpms::compose_discover(slots, row_idx(1), 1, no_bindings, 0, tpms::kNoCursor, 9000, &discover);
  const tpms::DrawOp* ages = find_text(discover, "meas");
  CHECK(ages != nullptr);
  CHECK(std::strstr(ages->text, "meas 8s") != nullptr);
  CHECK(std::strstr(ages->text, "pkt 4s") != nullptr);

  tpms::DrawList wheel;
  tpms::compose_wheel(slots, row_idx(1), 1, tpms::WheelAssignment{}, 0, 9000, &wheel);
  const tpms::DrawOp* measured = find_text(wheel, "measured 8s ago");
  const tpms::DrawOp* packet = find_text(wheel, "packet 4s ago");
  CHECK(measured != nullptr);
  CHECK(packet != nullptr);
  CHECK(std::strcmp(measured->text, packet->text) != 0);
  return true;
}

TEST_CASE("host/display_diag_is_honest", display_diag) {
  // D10: DIAG states unavailability and NOT IMPLEMENTED; shows the
  // keyboard-driver word; never implies a working radio step.
  tpms::DrawList list;
  tpms::compose_diag(false, true, &list);
  CHECK(find_text(list, "NOT IMPLEMENTED") != nullptr);
  CHECK(find_text(list, "unavailable by design") != nullptr);
  CHECK(find_text(list, "driver unverified") != nullptr);
  CHECK(find_text(list, "disabled") != nullptr);

  tpms::DrawList on;
  tpms::compose_diag(true, false, &on);
  CHECK(find_text(on, "enabled (bounded)") != nullptr);
  CHECK(find_text(on, "absent (driver unverified)") != nullptr);
  return true;
}

TEST_CASE("host/display_discover_window_shows_more_count", display_more_count) {
  // UI1: with more rows than fit, DISCOVER draws exactly the three
  // visible rows plus an N MORE count for the rest — never a clipped
  // fourth row.
  tpms::SensorSlot s[7] = {sleep_only_slot(0, 1000), sleep_only_slot(1, 1100),
                           sleep_only_slot(2, 1200), sleep_only_slot(3, 1300),
                           sleep_only_slot(4, 1400), sleep_only_slot(5, 1500),
                           sleep_only_slot(6, 1600)};
  const tpms::SensorSlot* rows[7] = {&s[0], &s[1], &s[2], &s[3], &s[4],
                                     &s[5], &s[6]};

  tpms::DrawList list;
  tpms::compose_discover(rows, row_idx(7), 7, no_bindings, 0, tpms::kNoCursor,
                         2000, &list);
  for (uint8_t i = 0; i < 3; ++i) {
    char pseudo[8];
    std::snprintf(pseudo, sizeof(pseudo), "S%u", static_cast<unsigned>(i));
    CHECK(find_text(list, pseudo) != nullptr);
  }
  CHECK(find_text(list, "S3") == nullptr);  // below the fold: not drawn
  CHECK(find_text(list, "S4") == nullptr);
  CHECK(find_text(list, "S5") == nullptr);
  CHECK(find_text(list, "S6") == nullptr);
  const tpms::DrawOp* more = find_text(list, " MORE");
  CHECK(more != nullptr);
  CHECK(std::strcmp(more->text, "4 MORE") == 0);  // 7 rows - 3 visible
  return true;
}

TEST_CASE("host/display_discover_cursor_scrolls_window", display_scroll_window) {
  // UI2: the cursor scrolls the window: selecting the last row slides
  // the listing so the selected sensor is visible and the earliest rows
  // leave it.
  tpms::SensorSlot s[7] = {sleep_only_slot(0, 1000), sleep_only_slot(1, 1100),
                           sleep_only_slot(2, 1200), sleep_only_slot(3, 1300),
                           sleep_only_slot(4, 1400), sleep_only_slot(5, 1500),
                           sleep_only_slot(6, 1600)};
  const tpms::SensorSlot* rows[7] = {&s[0], &s[1], &s[2], &s[3], &s[4],
                                     &s[5], &s[6]};

  tpms::DrawList list;
  tpms::compose_discover(rows, row_idx(7), 7, no_bindings, 6, tpms::kNoCursor,
                         2000, &list);
  CHECK(find_text(list, "S6") != nullptr);  // selected row scrolled into view
  CHECK(find_text(list, "S0") == nullptr);  // scrolled off the top
  return true;
}

TEST_CASE("host/display_discover_wheel_word_only_when_bound",
          discover_wheel_word) {
  // UI3/RC1: a wheel word appears ONLY on rows the operator explicitly
  // bound (an operator-made fact, never an inference); with no bindings
  // DISCOVER shows no wheel word at all.
  tpms::SensorSlot s0 = sleep_only_slot(0, 1000);
  tpms::SensorSlot s1 = sleep_only_slot(1, 1400);
  const tpms::SensorSlot* slots[2] = {&s0, &s1};

  tpms::DrawList list;
  tpms::compose_discover(slots, row_idx(2), 2, no_bindings, 0,
                         tpms::kNoCursor, 2400, &list);
  CHECK(!contains_wheel_word(list));

  tpms::WheelAssignment wheels;
  CHECK(wheels.stage(tpms::Wheel::front_left, 1));  // registry index 1
  CHECK(wheels.confirm());
  tpms::compose_discover(slots, row_idx(2), 2, wheels, 0, tpms::kNoCursor,
                         2400, &list);
  CHECK(find_text(list, "FL") != nullptr);
  return true;
}

TEST_CASE("host/display_discover_primary_row_is_large", discover_row_size) {
  // UI9: DISCOVER renders the primary row line — name, state word and
  // the bound wheel word — at kDiscoverRowSize (2x) for legibility,
  // with at most kDiscoverVisibleRows rows on screen; the signal hint
  // and the ages stay size-1 meta. Regression guard for the
  // illegible-screen report (2026-12-05).
  tpms::SensorSlot s0 = sleep_only_slot(0, 1000);
  tpms::SensorSlot s1 = sleep_only_slot(1, 1400);
  const tpms::SensorSlot* slots[2] = {&s0, &s1};
  tpms::WheelAssignment wheels;
  CHECK(wheels.stage(tpms::Wheel::front_left, 1));  // registry index 1
  CHECK(wheels.confirm());

  tpms::DrawList list;
  tpms::compose_discover(slots, row_idx(2), 2, wheels, 0, tpms::kNoCursor,
                         2400, &list);
  const tpms::DrawOp* name = find_text(list, "S0");
  CHECK(name != nullptr);
  // Literals pinned on purpose: this test IS the legibility contract.
  // A size-1 regression must fail here even if the constant changes with
  // it (tautology guard, mutation-verified 2026-12-05).
  CHECK(name->text_size == 2);
  const tpms::DrawOp* state = find_text(list, "MISSING");
  CHECK(state != nullptr);
  CHECK(state->text_size == 2);
  const tpms::DrawOp* wheel_word = find_text(list, "FL");
  CHECK(wheel_word != nullptr);
  CHECK(wheel_word->text_size == 2);
  const tpms::DrawOp* ages = find_text(list, "pkt");
  CHECK(ages != nullptr);
  CHECK(ages->text_size == 1);
  const tpms::DrawOp* sig = find_text(list, "dBm");
  CHECK(sig != nullptr);
  CHECK(sig->text_size == 1);

  // Rows are spaced by the stride and stay inside the listing area
  // (above the footer line at y=124).
  CHECK(name->y == tpms::kDiscoverFirstRowY);
  const tpms::DrawOp* name1 = find_text(list, "S1");
  CHECK(name1 != nullptr);
  CHECK(name1->y == tpms::kDiscoverFirstRowY + tpms::kDiscoverRowStride);
  CHECK(tpms::kDiscoverFirstRowY + tpms::kDiscoverRowStride + 16 < 124);
  return true;
}

TEST_CASE("host/display_discover_strongest_marker", discover_strongest) {
  // UI6: the strongest nearby row carries a presentation-only "*"
  // marker on its own line; with no strongest row the marker is absent.
  // The list order never changes: this is a hint, not a sort.
  tpms::SensorSlot s0 = sleep_only_slot(0, 1000);
  tpms::SensorSlot s1 = sleep_only_slot(1, 1400);
  const tpms::SensorSlot* slots[2] = {&s0, &s1};

  tpms::DrawList list;
  tpms::compose_discover(slots, row_idx(2), 2, no_bindings, 0, 1, 2400, &list);
  const tpms::DrawOp* marker = find_text(list, "*");
  CHECK(marker != nullptr);
  // Row 1's primary line (16px-tall size-2 rows, 32px stride), strongest
  // rather than selected.
  CHECK(marker->y == tpms::kDiscoverFirstRowY + tpms::kDiscoverRowStride);

  tpms::compose_discover(slots, row_idx(2), 2, no_bindings, 0,
                         tpms::kNoCursor, 2400, &list);
  CHECK(find_text(list, "*") == nullptr);
  return true;
}

namespace {

// Layout bounds: every op, text or rect, must land fully inside the
// 240x135 screen. Text boxes use the drawn (truncated) length. This is
// the guard that keeps footers, banners and long dynamic values from
// clipping on the real display.
bool ops_in_bounds(const tpms::DrawList& list, size_t* first_bad) {
  for (size_t i = 0; i < list.count; ++i) {
    const tpms::DrawOp& op = list.ops[i];
    const int32_t w =
        op.kind == tpms::DrawKind::text ? op.w : op.w;
    const int32_t x2 = static_cast<int32_t>(op.x) + w;
    const int32_t y2 = static_cast<int32_t>(op.y) + op.h;
    if (op.x < 0 || op.y < 0 || x2 > tpms::kScreenWidth ||
        y2 > tpms::kScreenHeight) {
      if (first_bad != nullptr) {
        *first_bad = i;
      }
      return false;
    }
  }
  return true;
}

}  // namespace

TEST_CASE("host/display_all_screens_within_bounds", display_bounds) {
  // D11: every screen in every realistic state stays inside 240x135:
  // four mixed wheels, a selected row, worst-case long dynamic values,
  // and the staged banner. Regression guard for the clipped footer found
  // in browser rendering (supervisor, 2026-11-27).
  tpms::SensorSlot fresh(0, tpms::SlotConfig{});
  tpms::SensorSlot stale(1, tpms::SlotConfig{});
  tpms::SensorSlot missing(2, tpms::SlotConfig{});
  tpms::SensorSlot long_values(3, tpms::SlotConfig{});
  fresh.observe(decode_payload(nominal_awake_payload(),
                               tpms::kDefaultProfile,
                               tpms::Source::advertisement, -50, 600000));
  stale.observe(decode_payload(nominal_awake_payload(),
                              tpms::kDefaultProfile,
                              tpms::Source::advertisement, -60, 500));
  missing.observe(decode_payload(real_sleep_payload(), tpms::kDefaultProfile,
                                 tpms::Source::advertisement, -72, 600000));
  long_values.observe(decode_payload(nominal_awake_payload(),
                                     tpms::kDefaultProfile,
                                     tpms::Source::advertisement, -90, 599000));
  const tpms::SensorSlot* slots[4] = {&fresh, &stale, &missing, &long_values};

  tpms::WheelAssignment wheels;
  CHECK(wheels.stage(tpms::Wheel::front_left, 0));
  CHECK(wheels.confirm());
  CHECK(wheels.stage(tpms::Wheel::front_right, 1));
  CHECK(wheels.confirm());
  CHECK(wheels.stage(tpms::Wheel::rear_left, 2));
  CHECK(wheels.confirm());
  CHECK(wheels.stage(tpms::Wheel::rear_right, 3));
  CHECK(wheels.confirm());

  size_t bad = 0;
  tpms::DrawList list;
  for (uint8_t selected = 0; selected < 4; ++selected) {
    tpms::compose_discover(slots, row_idx(4), 4, no_bindings, selected, tpms::kNoCursor, 601000, &list);
    CHECK(ops_in_bounds(list, &bad));
  }
  for (uint8_t q = 0; q < 4; ++q) {
    tpms::compose_compare(slots, row_idx(4), 4, wheels, q, 601000, &list);
    CHECK(ops_in_bounds(list, &bad));
  }
  for (uint8_t s = 0; s < 4; ++s) {
    tpms::compose_wheel(slots, row_idx(4), 4, wheels, s, 601000, &list);
    CHECK(ops_in_bounds(list, &bad));
  }
  for (uint8_t q = 0; q < 4; ++q) {
    tpms::compose_assign(slots, row_idx(4), 4, 3, q, 601000, &list);
    CHECK(ops_in_bounds(list, &bad));
  }
  tpms::compose_assign(slots, row_idx(4), 4, 3, 2, 601000, &list);
  tpms::WheelAssignment staged;
  CHECK(staged.stage(tpms::Wheel::front_left, 0));
  tpms::add_pending_banner(staged, &list);
  CHECK(ops_in_bounds(list, &bad));

  tpms::compose_diag(true, true, &list);
  CHECK(ops_in_bounds(list, &bad));
  tpms::compose_diag(false, false, &list);
  CHECK(ops_in_bounds(list, &bad));
  return true;
}

TEST_CASE("host/display_discover_bounds_scrolled_bound_long_values",
          discover_bounds_scroll) {
  // UI8: a full listing — a scrolled window over 7 rows, a wheel-bound
  // row and worst-case long values — stays inside 240x135.
  tpms::SensorSlot s[7] = {tpms::SensorSlot(0, tpms::SlotConfig{}),
                           tpms::SensorSlot(1, tpms::SlotConfig{}),
                           tpms::SensorSlot(2, tpms::SlotConfig{}),
                           tpms::SensorSlot(3, tpms::SlotConfig{}),
                           tpms::SensorSlot(4, tpms::SlotConfig{}),
                           tpms::SensorSlot(5, tpms::SlotConfig{}),
                           tpms::SensorSlot(6, tpms::SlotConfig{})};
  // Worst case: large measurement ages, sleep-only rows ("no meas ..."),
  // weak and unknown-feeling dBm values, all heard long ago.
  s[0].observe(decode_payload(nominal_awake_payload(), tpms::kDefaultProfile,
                              tpms::Source::advertisement, -50, 599000));
  s[1].observe(decode_payload(real_sleep_payload(), tpms::kDefaultProfile,
                              tpms::Source::advertisement, -90, 600000));
  s[2].observe(decode_payload(nominal_awake_payload(), tpms::kDefaultProfile,
                              tpms::Source::advertisement, -72, 500));
  s[3].observe(decode_payload(real_sleep_payload(), tpms::kDefaultProfile,
                              tpms::Source::advertisement, -61, 1000));
  s[4].observe(decode_payload(nominal_awake_payload(), tpms::kDefaultProfile,
                              tpms::Source::advertisement, -85, 598000));
  s[5].observe(decode_payload(real_sleep_payload(), tpms::kDefaultProfile,
                              tpms::Source::advertisement, -75, 599500));
  s[6].observe(decode_payload(nominal_awake_payload(), tpms::kDefaultProfile,
                              tpms::Source::advertisement, -66, 597000));
  const tpms::SensorSlot* rows[7] = {&s[0], &s[1], &s[2], &s[3], &s[4],
                                     &s[5], &s[6]};

  tpms::WheelAssignment wheels;
  CHECK(wheels.stage(tpms::Wheel::front_left, 6));  // registry index 6
  CHECK(wheels.confirm());

  size_t bad = 0;
  tpms::DrawList list;
  tpms::compose_discover(rows, row_idx(7), 7, wheels, 6, 0, 601000, &list);
  CHECK(ops_in_bounds(list, &bad));
  // The scrolled window really shows the bound, selected row.
  CHECK(find_text(list, "S6") != nullptr);
  CHECK(find_text(list, "FL") != nullptr);
  return true;
}
