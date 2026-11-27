// TPMS preview generator — renders the device layout composer's real
// DrawOp lists for a scripted user journey (TPMS-003).
//
// The scenes below are SIMULATED: every slot is built from labelled
// synthetic fixtures, never from a capture. The point is review: this tool
// emits the exact draw-op lists the Cardputer renderer executes, so the
// mockup page shows the true on-device layout, not a parallel design.
#include <cstdio>
#include <cstring>
#include <vector>

#include "tpms/display.h"
#include "tpms/protocol.h"
#include "tpms/state.h"
#include "tpms/wheels.h"

namespace {

using Bytes = std::vector<uint8_t>;

// The real captured sleep payload (manufacturer data after company id),
// recorded in CON-001.
const Bytes kSleepPayload = {0x01, 0xFE, 0x03};

// Synthetic awake payload built from the upstream-documented layout:
// pressure le16@3, temperature @5, battery mV le16@6. SIMULATED.
Bytes awake_payload(uint16_t raw_pressure, uint8_t raw_temp, uint16_t mv) {
  return {0x01, 0x02, 0x00, static_cast<uint8_t>(raw_pressure & 0xFF),
          static_cast<uint8_t>(raw_pressure >> 8), raw_temp,
          static_cast<uint8_t>(mv & 0xFF), static_cast<uint8_t>(mv >> 8)};
}

// Wrap a manufacturer payload in a complete advertisement AD stream.
Bytes advertisement_of(const Bytes& payload) {
  const uint8_t ad_len =
      static_cast<uint8_t>(1 + 2 + payload.size());
  Bytes out;
  out.push_back(0x02);  // flags AD
  out.push_back(0x01);
  out.push_back(0x06);
  out.push_back(ad_len);
  out.push_back(0xFF);
  out.push_back(0x2B);  // Tesla company id (never identity by itself)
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
  tpms::DrawList list;
};

void emit_scene(const Scene& scene) {
  static bool first = true;
  if (!first) {
    std::printf(",");
  }
  first = false;
  std::printf("{\"id\":\"%s\",\"title\":\"%s\",\"note\":\"%s\",\"ops\":[",
              scene.id, scene.title, scene.note);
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

}  // namespace

int main() {
  std::printf("{\"scenes\":[\n");

  // -- Scene: boot -------------------------------------------------------
  {
    tpms::WheelAssignment wheels;
    tpms::DrawList list;
    const tpms::SensorSlot* slots[1] = {nullptr};
    tpms::compose_grid(slots, 0, wheels, 0, 5000, &list);
    emit_scene({"boot", "1. Boot — no sensors yet",
                 "All four quadrants are titled by wheel position and say "
                 "unassigned; no sensor has been seen.", list});
  }

  // -- Scene: discovery ---------------------------------------------------
  {
    tpms::SensorSlot s0(0, tpms::SlotConfig{});
    tpms::SensorSlot s1(1, tpms::SlotConfig{});
    s0.observe(decode_replay(kSleepPayload, -58, 1000));
    s1.observe(decode_replay(kSleepPayload, -63, 1400));
    const tpms::SensorSlot* slots[2] = {&s0, &s1};
    tpms::WheelAssignment wheels;
    tpms::DrawList list;
    tpms::compose_grid(slots, 2, wheels, 1, 2400, &list);
    emit_scene({"discovery", "2. Discovery — two sensors heard",
                 "Sleep-only sensors appear as candidates (S0, S1) in slot "
                 "order with a signal hint; MISSING means no measurement "
                 "ever, never zero.", list});
  }

  // -- Scene: signal ambiguity (detail of a sleep-only sensor) -------------
  {
    tpms::SensorSlot s0(0, tpms::SlotConfig{});
    s0.observe(decode_replay(kSleepPayload, -58, 1000));
    const tpms::SensorSlot* slots[1] = {&s0};
    tpms::WheelAssignment wheels;
    tpms::DrawList list;
    tpms::compose_detail(slots, 1, wheels, 0, 2200, &list);
    emit_scene({"signal-ambiguity", "3. Signal is ambiguous — detail view",
                 "The detail view names the pseudonym, says unassigned, and "
                 "shows the signal hint with the words not identity.", list});
  }

  // -- Scene: candidate selection (assign mode) ---------------------------
  {
    tpms::SensorSlot s0(0, tpms::SlotConfig{});
    tpms::SensorSlot s1(1, tpms::SlotConfig{});
    s0.observe(decode_replay(kSleepPayload, -58, 1000));
    s1.observe(decode_replay(kSleepPayload, -63, 1400));
    const tpms::SensorSlot* slots[2] = {&s0, &s1};
    tpms::WheelAssignment wheels;
    tpms::DrawList list;
    tpms::compose_assign(slots, 2, wheels, 0, 1, 2400, &list);
    emit_scene({"candidate-selection", "4. Candidate selection — assign mode",
                 "Rows are slot order (never signal-sorted); the selected "
                 "row is inverted. Signal is printed as a hint only.", list});
  }

  // -- Scene: assignment staged -------------------------------------------
  {
    tpms::SensorSlot s0(0, tpms::SlotConfig{});
    tpms::SensorSlot s1(1, tpms::SlotConfig{});
    s0.observe(decode_replay(kSleepPayload, -58, 1000));
    s1.observe(decode_replay(kSleepPayload, -63, 1400));
    const tpms::SensorSlot* slots[2] = {&s0, &s1};
    tpms::WheelAssignment wheels;
    wheels.stage(tpms::Wheel::front_left, 1);
    tpms::DrawList list;
    tpms::compose_grid(slots, 2, wheels, 0, 2400, &list);
    emit_scene({"assignment-staged", "5. Assignment staged — nothing changed yet",
                 "The banner names the staged binding and the keys that "
                 "resolve it. Nothing is committed until enter.", list});
  }

  // -- Scene: all wheels assigned, mixed states ---------------------------
  {
    // FL=S1 fresh (measured 4s ago), FR=S0 stale (measured 12m ago),
    // RL=S2 missing (sleep-only), RR=S3 fresh with different values.
    tpms::SensorSlot s0(0, tpms::SlotConfig{});
    tpms::SensorSlot s1(1, tpms::SlotConfig{});
    tpms::SensorSlot s2(2, tpms::SlotConfig{});
    tpms::SensorSlot s3(3, tpms::SlotConfig{});
    s0.observe(decode_replay(awake_payload(390, 72, 3054), -61, 1000));
    s1.observe(decode_replay(awake_payload(385, 68, 3120), -57, 719000));
    s2.observe(decode_replay(kSleepPayload, -66, 719500));
    s3.observe(decode_replay(awake_payload(402, 75, 2987), -59, 719600));
    const tpms::SensorSlot* slots[4] = {&s0, &s1, &s2, &s3};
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
    tpms::compose_grid(slots, 4, wheels, 0, 720000, &list);
    emit_scene({"all-assigned", "6. All wheels assigned — mixed honesty",
                 "Voltage is primary. FL fresh, FR stale (amber), RL "
                 "missing (sleep-only, battery unavailable), RR fresh.", list});
  }

  // -- Scene: detail with a measurement ------------------------------------
  {
    tpms::SensorSlot s1(1, tpms::SlotConfig{});
    s1.observe(decode_replay(awake_payload(385, 68, 3120), -57, 716000));
    s1.observe(decode_replay(kSleepPayload, -57, 719600));
    const tpms::SensorSlot* slots[1] = {&s1};
    tpms::WheelAssignment wheels;
    wheels.stage(tpms::Wheel::front_left, 1);
    wheels.confirm();
    tpms::DrawList list;
    tpms::compose_detail(slots, 1, wheels, 0, 720000, &list);
    emit_scene({"detail-voltage", "7. Single-wheel detail — voltage primary",
                 "Tyre battery voltage is the large reading (the brief's "
                 "primary outcome) with pressure and temperature secondary; "
                 "measurement age and packet age are separate labelled "
                 "values.", list});
  }

  // -- Scene: stale and unassigned honesty --------------------------------
  {
    tpms::SensorSlot s0(0, tpms::SlotConfig{});
    tpms::SensorSlot s1(1, tpms::SlotConfig{});
    s0.observe(decode_replay(awake_payload(390, 72, 3054), -61, 30000));
    s1.observe(decode_replay(kSleepPayload, -68, 32000));
    const tpms::SensorSlot* slots[2] = {&s0, &s1};
    tpms::WheelAssignment wheels;
    wheels.stage(tpms::Wheel::front_left, 0);
    wheels.confirm();  // FL = S0
    tpms::DrawList list;
    tpms::compose_grid(slots, 2, wheels, 2, 900000, &list);
    emit_scene({"stale-unavailable", "8. Stale and unavailable, said in words",
                 "FL is stale (measured 14m ago, amber); the other quadrants "
                 "are unassigned with a candidate sensor and its signal "
                 "hint. No number is invented for any missing field.", list});
  }

  std::printf("]}\n");
  return 0;
}
