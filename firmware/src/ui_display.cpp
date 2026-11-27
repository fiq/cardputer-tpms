// Cardputer display UI — implementation (compile-gated, see ui_display.h).
#if TPMS_ENABLE_DISPLAY

#include "ui_display.h"

#include <M5GFX.h>

namespace tpms {
namespace {

M5GFX gDisplay;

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

}  // namespace

void display_begin() { gDisplay.init(); }

void display_render(const SensorSlot* const* slots, uint8_t assigned_count,
                    uint32_t now_ms) {
  gDisplay.setRotation(1);  // 240x135 landscape
  gDisplay.fillRect(0, 0, gDisplay.width(), gDisplay.height(), TFT_BLACK);
  gDisplay.setTextSize(1);
  const uint8_t shown =
      assigned_count > 4 ? 4 : assigned_count;
  const int16_t cell_w = gDisplay.width() / 2;
  const int16_t cell_h = gDisplay.height() / 2;
  for (uint8_t i = 0; i < shown; ++i) {
    const int16_t x = (i % 2) * cell_w + 4;
    const int16_t y = (i / 2) * cell_h + 4;
    const SensorSlot::Status status = slots[i]->status(now_ms);
    gDisplay.setCursor(x, y);
    gDisplay.printf("slot%u %s", slots[i]->slot_index(),
                    freshness_word(status.freshness));
    gDisplay.setCursor(x, y + 12);
    // Voltage is the primary value: large type where it exists. The
    // "unavailable" word stays small so it can never masquerade as a number
    // and always fits its half-screen cell.
    if (status.has_measurement && status.last.has_battery) {
      gDisplay.setTextSize(2);
      gDisplay.printf("%.3fV", static_cast<double>(status.last.battery_volts));
      gDisplay.setTextSize(1);
    } else {
      gDisplay.print("battery unavailable");
    }
    gDisplay.setCursor(x, y + 34);
    gDisplay.printf("%lus %lu/%lu/%lu",
                    static_cast<unsigned long>(status.heard_age_ms / 1000),
                    static_cast<unsigned long>(slots[i]->activity().advertisement_count),
                    static_cast<unsigned long>(slots[i]->activity().sleep_count),
                    static_cast<unsigned long>(slots[i]->activity().awake_count));
  }
  gDisplay.display();
}

}  // namespace tpms

#endif  // TPMS_ENABLE_DISPLAY
