// Acceptance tests D1-D9 for display.h: the 240x135 layout composer.
// Every state is a word plus a colour (never colour alone), ages are two
// separate labelled values, unavailable is a word, a pending assignment is
// a visible banner, controls are always on screen, and voltage is the
// primary value (TPMS-BRIEF.md) with pressure and temperature secondary
// (TPMS-003).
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

// A slot that measured once at `measured_ms` (synthetic awake vector).
tpms::SensorSlot measured_slot(uint8_t index, uint32_t measured_ms) {
  tpms::SensorSlot slot(index, tpms::SlotConfig{});
  slot.observe(decode_payload(nominal_awake_payload(), tpms::kDefaultProfile,
                              tpms::Source::advertisement, -61, measured_ms));
  return slot;
}

// A slot that only ever sent sleep frames: heard, never measured.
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

const tpms::DrawOp* find_rect(const tpms::DrawList& list, int16_t x, int16_t y,
                              int16_t w, int16_t h) {
  for (size_t i = 0; i < list.count; ++i) {
    const tpms::DrawOp& op = list.ops[i];
    if (op.kind == tpms::DrawKind::rect && op.x == x && op.y == y &&
        op.w == w && op.h == h) {
      return &op;
    }
  }
  return nullptr;
}

tpms::DrawList grid_with(const tpms::SensorSlot* const* slots,
                         uint8_t count, const tpms::WheelAssignment& wheels,
                         uint8_t cursor, uint32_t now_ms) {
  tpms::DrawList list;
  tpms::compose_grid(slots, count, wheels, cursor, now_ms, &list);
  return list;
}

}  // namespace

TEST_CASE("host/display_grid_labels_every_wheel_position", display_grid_labels) {
  // D1: all four quadrant titles are explicit wheel positions; an unbound
  // quadrant carries the word unassigned plus the sensor pseudonym.
  tpms::SensorSlot s0 = sleep_only_slot(0, 1000);
  tpms::SensorSlot s1 = sleep_only_slot(1, 2000);
  const tpms::SensorSlot* slots[2] = {&s0, &s1};

  tpms::WheelAssignment wheels;  // nothing bound
  const tpms::DrawList list = grid_with(slots, 2, wheels, tpms::kNoCursor, 3000);

  CHECK(find_text(list, "FL") != nullptr);
  CHECK(find_text(list, "FR") != nullptr);
  CHECK(find_text(list, "RL") != nullptr);
  CHECK(find_text(list, "RR") != nullptr);
  CHECK(find_text(list, "unassigned") != nullptr);
  CHECK(find_text(list, "S0") != nullptr);
  CHECK(find_text(list, "S1") != nullptr);
  return true;
}

TEST_CASE("host/display_grid_bound_wheel_shows_state_word_and_colour",
          display_grid_state_word) {
  // D2: fresh/stale/missing are words with distinct colours.
  tpms::SensorSlot fresh = measured_slot(0, 600000);
  tpms::SensorSlot stale = measured_slot(1, 500);
  tpms::SensorSlot missing = sleep_only_slot(2, 600000);
  const tpms::SensorSlot* slots[3] = {&fresh, &stale, &missing};

  tpms::WheelAssignment wheels;
  CHECK(wheels.stage(tpms::Wheel::front_left, 0));
  CHECK(wheels.confirm());
  CHECK(wheels.stage(tpms::Wheel::front_right, 1));
  CHECK(wheels.confirm());
  CHECK(wheels.stage(tpms::Wheel::rear_left, 2));
  CHECK(wheels.confirm());

  // fresh: measured 1s ago; stale: measured 600.5s ago; missing: sleep-only.
  const tpms::DrawList list = grid_with(slots, 3, wheels, tpms::kNoCursor,
                                         601000);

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

TEST_CASE("host/display_unmeasured_field_is_word_unavailable",
          display_unavailable_word) {
  // D3: a field the frame did not carry renders the word unavailable,
  // never a zero and never a bare dash. Voltage is primary in the grid.
  tpms::SensorSlot s0 = sleep_only_slot(0, 1000);
  const tpms::SensorSlot* slots[1] = {&s0};
  tpms::WheelAssignment wheels;
  CHECK(wheels.stage(tpms::Wheel::front_left, 0));
  CHECK(wheels.confirm());

  const tpms::DrawList list = grid_with(slots, 1, wheels, tpms::kNoCursor, 2000);
  CHECK(find_text(list, "unavailable") != nullptr);

  tpms::DrawList detail;
  tpms::compose_detail(slots, 1, wheels, 0, 2000, &detail);
  const tpms::DrawOp* pressure = find_text(detail, "pressure");
  CHECK(pressure != nullptr);
  CHECK(std::strstr(pressure->text, "unavailable") != nullptr);
  const tpms::DrawOp* battery = find_text(detail, "battery");
  CHECK(battery != nullptr);
  CHECK(std::strstr(battery->text, "unavailable") != nullptr);
  return true;
}

TEST_CASE("host/display_measurement_and_packet_age_are_separate",
          display_two_ages) {
  // D4: measurement age and packet (heard) age are separate labelled values.
  // Slot 0 measured at 1000 ms and was last heard (sleep) at 5000 ms.
  tpms::SensorSlot slot(0, tpms::SlotConfig{});
  slot.observe(decode_payload(nominal_awake_payload(), tpms::kDefaultProfile,
                              tpms::Source::advertisement, -61, 1000));
  slot.observe(decode_payload(real_sleep_payload(), tpms::kDefaultProfile,
                              tpms::Source::advertisement, -61, 5000));
  const tpms::SensorSlot* slots[1] = {&slot};

  tpms::WheelAssignment wheels;
  CHECK(wheels.stage(tpms::Wheel::front_left, 0));
  CHECK(wheels.confirm());

  const tpms::DrawList list = grid_with(slots, 1, wheels, tpms::kNoCursor, 9000);
  // The grid renders both ages on one labelled line; the labels keep the
  // two ages separate and unambiguous.
  const tpms::DrawOp* ages = find_text(list, "meas");
  CHECK(ages != nullptr);
  CHECK(std::strstr(ages->text, "meas 8s") != nullptr);  // 9000-1000
  CHECK(std::strstr(ages->text, "pkt 4s") != nullptr);   // 9000-5000
  CHECK(std::strstr(ages->text, "no meas") == nullptr);

  tpms::DrawList detail;
  tpms::compose_detail(slots, 1, wheels, 0, 9000, &detail);
  const tpms::DrawOp* measured = find_text(detail, "measured");
  const tpms::DrawOp* packet = find_text(detail, "packet");
  CHECK(measured != nullptr);
  CHECK(packet != nullptr);
  CHECK(std::strstr(measured->text, "8s") != nullptr);
  CHECK(std::strstr(packet->text, "4s") != nullptr);
  CHECK(std::strcmp(measured->text, packet->text) != 0);
  return true;
}

TEST_CASE("host/display_detail_voltage_primary_and_large",
          display_detail_large) {
  // D5: the single-wheel view renders tyre battery voltage LARGE (the
  // brief's primary outcome) plus pressure, temperature, both ages, signal
  // and the explicit wheel identity.
  tpms::SensorSlot slot = measured_slot(0, 1000);
  slot.observe(decode_payload(real_sleep_payload(), tpms::kDefaultProfile,
                              tpms::Source::advertisement, -61, 2000));
  const tpms::SensorSlot* slots[1] = {&slot};

  tpms::WheelAssignment wheels;
  CHECK(wheels.stage(tpms::Wheel::front_left, 0));
  CHECK(wheels.confirm());

  tpms::DrawList detail;
  tpms::compose_detail(slots, 1, wheels, 0, 3000, &detail);

  const tpms::DrawOp* voltage = find_text(detail, "3.05");
  CHECK(voltage != nullptr);
  CHECK(voltage->text_size >= tpms::kDetailValueSize);  // primary: largest
  CHECK(std::strstr(voltage->text, "V") != nullptr);
  const tpms::DrawOp* pressure = find_text(detail, "2.90");
  CHECK(pressure != nullptr);
  CHECK(pressure->text_size < voltage->text_size);  // secondary: smaller
  CHECK(find_text(detail, "22.0") != nullptr);     // temperature
  CHECK(find_text(detail, "FL") != nullptr);      // explicit wheel identity
  return true;
}

TEST_CASE("host/display_grid_voltage_is_primary_value", display_grid_primary) {
  // D5b: the grid cell's large value is the tyre battery voltage; pressure
  // and temperature share the secondary line.
  tpms::SensorSlot slot = measured_slot(0, 1000);
  const tpms::SensorSlot* slots[1] = {&slot};
  tpms::WheelAssignment wheels;
  CHECK(wheels.stage(tpms::Wheel::front_left, 0));
  CHECK(wheels.confirm());

  const tpms::DrawList list = grid_with(slots, 1, wheels, tpms::kNoCursor, 2000);
  const tpms::DrawOp* value = find_text(list, "3.05V");
  CHECK(value != nullptr);
  CHECK(value->text_size >= tpms::kGridValueSize);
  const tpms::DrawOp* second = find_text(list, "2.90bar");
  CHECK(second != nullptr);
  CHECK(second->text_size < value->text_size);
  return true;
}

TEST_CASE("host/display_pending_assignment_renders_banner",
          display_pending_banner) {
  // D6: a staged binding is a banner naming wheel, slot and the words
  // confirm and cancel, with the keys that resolve it.
  tpms::SensorSlot s0 = sleep_only_slot(0, 1000);
  const tpms::SensorSlot* slots[1] = {&s0};

  tpms::WheelAssignment wheels;
  CHECK(wheels.stage(tpms::Wheel::rear_right, 0));
  CHECK(wheels.has_pending());

  const tpms::DrawList list = grid_with(slots, 1, wheels, tpms::kNoCursor, 2000);
  const tpms::DrawOp* banner = find_text(list, "enter=confirm");
  CHECK(banner != nullptr);
  CHECK(std::strstr(banner->text, "RR") != nullptr);
  CHECK(std::strstr(banner->text, "S0") != nullptr);
  CHECK(std::strstr(banner->text, "esc=cancel") != nullptr);
  return true;
}

TEST_CASE("host/display_signal_is_labelled_hint_not_identity",
          display_signal_hint) {
  // D7: RSSI appears only as a labelled signal hint next to an explicit
  // not-identity word; an unbound sensor never displays a wheel position.
  tpms::SensorSlot s0 = sleep_only_slot(0, 1000);
  const tpms::SensorSlot* slots[1] = {&s0};

  tpms::WheelAssignment wheels;  // unbound on purpose
  const tpms::DrawList list = grid_with(slots, 1, wheels, tpms::kNoCursor, 2000);
  const tpms::DrawOp* sig = find_text(list, "sig");
  CHECK(sig != nullptr);
  CHECK(std::strstr(sig->text, "-72") != nullptr);

  tpms::DrawList detail;
  tpms::compose_detail(slots, 1, wheels, 0, 2000, &detail);
  const tpms::DrawOp* signal = find_text(detail, "signal");
  CHECK(signal != nullptr);
  CHECK(std::strstr(signal->text, "hint") != nullptr);
  CHECK(std::strstr(signal->text, "not identity") != nullptr);

  // The unbound quadrant names the pseudonym, not a wheel position.
  const tpms::DrawOp* pseudo = find_text(list, "S0");
  CHECK(pseudo != nullptr);
  CHECK(std::strstr(pseudo->text, "FL") == nullptr);
  CHECK(std::strstr(pseudo->text, "FR") == nullptr);
  CHECK(std::strstr(pseudo->text, "RL") == nullptr);
  CHECK(std::strstr(pseudo->text, "RR") == nullptr);
  return true;
}

TEST_CASE("host/display_detail_unbound_slot_names_pseudonym",
          display_detail_unbound) {
  // A detail view of an unbound slot is explicit about being unassigned.
  tpms::SensorSlot s0 = sleep_only_slot(0, 1000);
  const tpms::SensorSlot* slots[1] = {&s0};

  tpms::WheelAssignment wheels;
  tpms::DrawList detail;
  tpms::compose_detail(slots, 1, wheels, 0, 2000, &detail);
  CHECK(find_text(detail, "unassigned") != nullptr);
  CHECK(find_text(detail, "S0") != nullptr);
  return true;
}

TEST_CASE("host/display_grid_shows_cursor_and_controls",
          display_grid_cursor_controls) {
  // D8: the keyboard cursor is a visible frame and the controls are
  // always on screen (a=assign, enter=detail, u=undo).
  tpms::SensorSlot s0 = sleep_only_slot(0, 1000);
  const tpms::SensorSlot* slots[1] = {&s0};
  tpms::WheelAssignment wheels;

  const tpms::DrawList list = grid_with(slots, 1, wheels, 0, 2000);
  // Selection frame: top edge of quadrant 0 plus the left edge.
  CHECK(find_rect(list, 0, 0, 120, 1) != nullptr);
  CHECK(find_rect(list, 0, 0, 1, 62) != nullptr);
  const tpms::DrawOp* controls = find_text(list, "a=assign");
  CHECK(controls != nullptr);
  CHECK(std::strstr(controls->text, "enter=detail") != nullptr);
  CHECK(std::strstr(controls->text, "u=undo") != nullptr);
  return true;
}

TEST_CASE("host/display_assign_view_rows_hint_and_controls",
          display_assign_view) {
  // D9: the assignment view names the wheel, lists candidate sensors with
  // signal as a hint, inverts the selected row, and shows the controls
  // plus the not-identity words.
  tpms::SensorSlot s0 = sleep_only_slot(0, 1000);
  tpms::SensorSlot s1 = sleep_only_slot(1, 1200);
  const tpms::SensorSlot* slots[2] = {&s0, &s1};
  tpms::WheelAssignment wheels;

  tpms::DrawList list;
  tpms::compose_assign(slots, 2, wheels, 0, 1, 2000, &list);

  const tpms::DrawOp* title = find_text(list, "ASSIGN FL");
  CHECK(title != nullptr);
  // Selected row (S1) inverted: the full-width highlight rect exists and
  // the selected row text is banner-coloured.
  CHECK(find_rect(list, 0, 26, tpms::kScreenWidth, 13) != nullptr);
  const tpms::DrawOp* selected = find_text(list, "S1 sig=-72dBm");
  CHECK(selected != nullptr);
  CHECK(selected->color == tpms::kColorBannerText);
  const tpms::DrawOp* hint = find_text(list, "not identity");
  CHECK(hint != nullptr);
  CHECK(find_text(list, "enter=stage") != nullptr);
  CHECK(find_text(list, "esc=cancel") != nullptr);
  return true;
}
