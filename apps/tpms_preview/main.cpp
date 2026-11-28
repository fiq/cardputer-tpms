// TPMS preview generator — renders the device layout composer's real
// DrawOp lists for the journey IA (TPMS-003 v2).
//
// The scenes below are SIMULATED: every slot is built from labelled
// synthetic fixtures, never from a capture. This tool emits the exact
// draw-op lists the Cardputer renderer executes, plus the key that
// produces each journey step, so the mockup page can play the journey.
#include <cstdio>
#include <cstring>
#include <vector>

#include "tpms/display.h"
#include "tpms/protocol.h"
#include "tpms/state.h"
#include "tpms/wheels.h"

namespace {

using Bytes = std::vector<uint8_t>;

const Bytes kSleepPayload = {0x01, 0xFE, 0x03};

Bytes awake_payload(uint16_t raw_pressure, uint8_t raw_temp, uint16_t mv) {
  return {0x01, 0x02, 0x00, static_cast<uint8_t>(raw_pressure & 0xFF),
          static_cast<uint8_t>(raw_pressure >> 8), raw_temp,
          static_cast<uint8_t>(mv & 0xFF), static_cast<uint8_t>(mv >> 8)};
}

Bytes advertisement_of(const Bytes& payload) {
  const uint8_t ad_len = static_cast<uint8_t>(1 + 2 + payload.size());
  Bytes out;
  out.push_back(0x02);
  out.push_back(0x01);
  out.push_back(0x06);
  out.push_back(ad_len);
  out.push_back(0xFF);
  out.push_back(0x2B);
  out.push_back(0x02);
  out.insert(out.end(), payload.begin(), payload.end());
  return out;
}

tpms::Reading decode_replay(const Bytes& payload, int16_t rssi, uint32_t ms) {
  const Bytes adv = advertisement_of(payload);
  return tpms::decode_advertisement(adv.data(), adv.size(),
                                    tpms::kDefaultProfile, tpms::Source::replay,
                                    rssi, ms);
}

struct Scene {
  const char* id;
  const char* title;
  const char* note;
  const char* key;  // the key that produced this step (journey playback)
  tpms::DrawList list;
};

void emit_scene(const Scene& scene) {
  static bool first = true;
  if (!first) {
    std::printf(",");
  }
  first = false;
  std::printf(
      "{\"id\":\"%s\",\"title\":\"%s\",\"note\":\"%s\",\"key\":\"%s\","
      "\"ops\":[",
      scene.id, scene.title, scene.note, scene.key);
  for (size_t i = 0; i < scene.list.count; ++i) {
    const tpms::DrawOp& op = scene.list.ops[i];
    if (i > 0) {
      std::printf(",");
    }
    if (op.kind == tpms::DrawKind::rect) {
      std::printf("{\"kind\":\"rect\",\"x\":%d,\"y\":%d,\"w\":%d,\"h\":%d,"
                  "\"color\":%u}",
                  op.x, op.y, op.w, op.h, op.color);
    } else {
      std::printf("{\"kind\":\"text\",\"x\":%d,\"y\":%d,\"size\":%u,"
                  "\"color\":%u,\"text\":\"",
                  op.x, op.y, op.text_size, op.color);
      for (const char* p = op.text; *p != '\0'; ++p) {
        if (*p == '"' || *p == '\\') {
          std::putchar('\\');
        }
        std::putchar(*p);
      }
      std::printf("\"}");
    }
  }
  std::printf("]}\n");
}

tpms::WheelAssignment kEmptyWheelsInstance;
const tpms::WheelAssignment& kEmptyWheels = kEmptyWheelsInstance;

}  // namespace

int main() {
  std::printf("{\"scenes\":[\n");

  // 1. DISCOVER, empty.
  {
    tpms::DrawList list;
    tpms::compose_discover(nullptr, nullptr, 0, kEmptyWheels,
                           tpms::kNoCursor, tpms::kNoCursor, 5000, &list);
    emit_scene({"discover-empty", "1. Discover — nothing yet",
                 "No sensors have been seen. The screen says so in words; "
                 "enter is a documented no-op. No wheel positions appear.",
                 "boot", list});
  }

  // 2. DISCOVER, two sleep-only candidates.
  {
    tpms::SensorSlot s0(0, tpms::SlotConfig{});
    tpms::SensorSlot s1(1, tpms::SlotConfig{});
    s0.observe(decode_replay(kSleepPayload, -58, 1000));
    s1.observe(decode_replay(kSleepPayload, -63, 1400));
    const tpms::SensorSlot* slots[2] = {&s0, &s1};
    const uint8_t idx2[2] = {0, 1};
    tpms::DrawList list;
    tpms::compose_discover(slots, idx2, 2, kEmptyWheels, 1,
                           tpms::kNoCursor, 2400, &list);
    emit_scene({"discover", "2. Discover — candidates, signal as a hint",
                 "Rows are stable slot order, never signal-sorted. Signal "
                 "is a bar + dBm + the word hint; MISSING means no "
                 "measurement ever.", "passive scan", list});
  }

  // 3. DISCOVER, three candidates, one awake.
  {
    tpms::SensorSlot s0(0, tpms::SlotConfig{});
    tpms::SensorSlot s1(1, tpms::SlotConfig{});
    tpms::SensorSlot s2(2, tpms::SlotConfig{});
    s0.observe(decode_replay(kSleepPayload, -58, 1000));
    s1.observe(decode_replay(awake_payload(385, 68, 3120), -52, 2000));
    s2.observe(decode_replay(kSleepPayload, -77, 2200));
    const tpms::SensorSlot* slots[3] = {&s0, &s1, &s2};
    const uint8_t idx3[3] = {0, 1, 2};
    tpms::DrawList list;
    tpms::compose_discover(slots, idx3, 3, kEmptyWheels, 1, 1, 3000,
                           &list);
    emit_scene({"discover-awake", "3. Discover — one candidate measured",
                 "S1 carries an awake frame: FRESH word in green, real "
                 "voltage available. The other two stay MISSING with "
                 "words, never zeros.", "down", list});
  }

  // 4. ASSIGN for S1, cursor on FL.
  {
    tpms::SensorSlot s1(1, tpms::SlotConfig{});
    s1.observe(decode_replay(awake_payload(385, 68, 3120), -52, 2000));
    const tpms::SensorSlot* slots[4] = {&s1, &s1, &s1, &s1};
    const uint8_t idx1[1] = {1};
    tpms::DrawList list;
    tpms::compose_assign(slots, idx1, 1, 0, 0, 3000, &list);
    emit_scene({"assign", "4. Assign — which wheel is S1?",
                 "The car glyph fixes orientation (FRONT at top); the "
                 "cursor highlights the wheel under selection. The "
                 "candidate's signal is repeated with the not-identity "
                 "words.", "enter", list});
  }

  // 5. ASSIGN with a staged binding (banner).
  {
    tpms::SensorSlot s1(1, tpms::SlotConfig{});
    s1.observe(decode_replay(awake_payload(385, 68, 3120), -52, 2000));
    const tpms::SensorSlot* slots[4] = {&s1, &s1, &s1, &s1};
    const uint8_t idx1[1] = {1};
    tpms::WheelAssignment wheels;
    wheels.stage(tpms::Wheel::front_left, 1);
    tpms::DrawList list;
    tpms::compose_assign(slots, idx1, 1, 0, 0, 3000, &list);
    tpms::add_pending_banner(wheels, &list);
    emit_scene({"assign-staged", "5. Staged — nothing committed yet",
                 "The banner names the staged binding and the keys that "
                 "resolve it. A second enter confirms; esc cancels; u "
                 "undoes after the fact.", "enter", list});
  }

  // 6. COMPARE, one wheel bound.
  {
    tpms::SensorSlot s1(1, tpms::SlotConfig{});
    s1.observe(decode_replay(awake_payload(385, 68, 3120), -52, 719000));
    const tpms::SensorSlot* slots[2] = {&s1, &s1};
    const uint8_t idxc[2] = {0, 1};
    tpms::WheelAssignment wheels;
    wheels.stage(tpms::Wheel::front_left, 1);
    wheels.confirm();
    tpms::DrawList list;
    tpms::compose_compare(slots, idxc, 2, wheels, 0, 720000, &list);
    emit_scene({"compare-partial", "6. Compare — one wheel bound",
                 "Unassigned wheels are empty outlines with the word "
                 "unassigned — a candidate sensor NEVER borrows a wheel "
                 "position. Cursor on FL.", "enter (confirm)", list});
  }

  // 7. COMPARE, all bound, mixed honesty.
  {
    tpms::SensorSlot s0(0, tpms::SlotConfig{});
    tpms::SensorSlot s1(1, tpms::SlotConfig{});
    tpms::SensorSlot s2(2, tpms::SlotConfig{});
    tpms::SensorSlot s3(3, tpms::SlotConfig{});
    s0.observe(decode_replay(awake_payload(390, 72, 3054), -61, 1000));
    s1.observe(decode_replay(awake_payload(385, 68, 3120), -57, 719000));
    s2.observe(decode_replay(kSleepPayload, -66, 719500));
    s3.observe(decode_replay(awake_payload(402, 75, 2987), -59, 719600));
    const tpms::SensorSlot* slots[4] = {&s0, &s1, &s2, &s3};
    const uint8_t idx4[4] = {0, 1, 2, 3};
    tpms::WheelAssignment wheels;
    wheels.stage(tpms::Wheel::front_left, 1);
    wheels.confirm();
    wheels.stage(tpms::Wheel::front_right, 0);
    wheels.confirm();
    wheels.stage(tpms::Wheel::rear_left, 2);
    wheels.confirm();
    wheels.stage(tpms::Wheel::rear_right, 3);
    wheels.confirm();
    tpms::DrawList list;
    tpms::compose_compare(slots, idx4, 4, wheels, 0, 720000, &list);
    emit_scene({"compare-all", "7. Compare — four wheels, honest states",
                 "Voltage is primary in every cell. FL fresh, FR stale "
                 "(amber word), RL missing (word, battery unavailable), "
                 "RR fresh.", "c (page)", list});
  }

  // 8. WHEEL view.
  {
    tpms::SensorSlot s1(1, tpms::SlotConfig{});
    s1.observe(decode_replay(awake_payload(385, 68, 3120), -57, 716000));
    s1.observe(decode_replay(kSleepPayload, -57, 719600));
    const tpms::SensorSlot* slots[1] = {&s1};
    const uint8_t idxw[1] = {1};
    tpms::WheelAssignment wheels;
    wheels.stage(tpms::Wheel::front_left, 1);
    wheels.confirm();
    tpms::DrawList list;
    tpms::compose_wheel(slots, idxw, 1, wheels, 0, 720000, &list);
    emit_scene({"wheel", "8. Wheel — voltage primary",
                 "Tyre battery voltage is the large reading (the brief's "
                 "primary outcome); pressure and temperature are "
                 "secondary; measurement age and packet age are separate "
                 "labelled values.", "enter", list});
  }

  // 9. DIAG.
  {
    tpms::DrawList list;
    tpms::compose_diag(false, true, &list);
    emit_scene({"diag", "9. Diag — honest by design",
                 "The advanced diagnostics screen says what is true: the "
                 "radio step is NOT IMPLEMENTED, the result is "
                 "unavailable by design, and the keyboard driver is "
                 "unverified. No screen implies a working diagnostic.",
                 "x (page)", list});
  }

  std::printf("]}\n");
  return 0;
}
