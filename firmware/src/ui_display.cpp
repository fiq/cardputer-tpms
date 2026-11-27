// Cardputer display UI — implementation (compile-gated, see ui_display.h).
#if TPMS_ENABLE_DISPLAY

#include "ui_display.h"

#include <M5Cardputer.h>

#include <cstring>

namespace tpms {
namespace {

// Previous frame for diffing. DrawOp is a POD; the composer zero-
// initialises every op before filling it, so memcmp is stable.
DrawList gPrev;
bool gHasPrev = false;
bool gBoardDetected = false;

struct Box {
  int16_t x;
  int16_t y;
  int16_t w;
  int16_t h;
};

Box box_of(const DrawOp& op) {
  if (op.kind == DrawKind::rect) {
    return {op.x, op.y, op.w, op.h};
  }
  // Font metric shared with the composer: size 1 is 6x8 px per character.
  const int16_t w =
      static_cast<int16_t>(6 * op.text_size * std::strlen(op.text));
  return {op.x, op.y, w, static_cast<int16_t>(8 * op.text_size)};
}

void erase(const Box& box) {
  M5Cardputer.Display.fillRect(box.x, box.y, box.w, box.h, kColorBg);
}

void apply(const DrawOp& op) {
  if (op.kind == DrawKind::rect) {
    M5Cardputer.Display.fillRect(op.x, op.y, op.w, op.h, op.color);
    return;
  }
  M5Cardputer.Display.setTextColor(op.color);
  M5Cardputer.Display.setTextSize(op.text_size);
  M5Cardputer.Display.setCursor(op.x, op.y);
  M5Cardputer.Display.print(op.text);
}

bool same_op(const DrawOp& a, const DrawOp& b) {
  return a.kind == b.kind && a.x == b.x && a.y == b.y && a.w == b.w &&
         a.h == b.h && a.color == b.color && a.text_size == b.text_size &&
         std::memcmp(a.text, b.text, sizeof(a.text)) == 0;
}

}  // namespace

void display_begin() {
  // One official-SDK bring-up owns the panel and the keyboard reader
  // (TCA8418 on Cardputer-Adv, GPIO matrix on the original Cardputer).
  m5::M5Unified::config_t cfg = M5.config();
  cfg.internal_imu = false;
  cfg.internal_rtc = false;
  cfg.internal_spk = false;
  cfg.internal_mic = false;
  M5Cardputer.begin(cfg, true);  // keyboard enabled
  M5Cardputer.Display.setRotation(1);      // 240x135 landscape
  M5Cardputer.Display.setBrightness(255);  // full backlight, outdoor
  M5Cardputer.Display.fillScreen(kColorBg);
  const m5gfx::board_t board = M5.getBoard();
  gBoardDetected = board == m5gfx::board_M5Cardputer ||
                   board == m5gfx::board_M5CardputerADV;
  if (!gBoardDetected) {
    Serial.println(
        "keyboard: board not detected as Cardputer; reader may be absent "
        "(unverified)");
  }
}

bool keyboard_board_detected() { return gBoardDetected; }

void display_render(const DrawList& list) {
  if (!gHasPrev || gPrev.count != list.count) {
    // Layout changed: one full repaint, then diff again.
    M5Cardputer.Display.fillScreen(kColorBg);
    for (size_t i = 0; i < list.count; ++i) {
      apply(list.ops[i]);
    }
  } else {
    // Diff: erase the union of old and new bounds, then redraw.
    for (size_t i = 0; i < list.count; ++i) {
      if (!same_op(gPrev.ops[i], list.ops[i])) {
        erase(box_of(gPrev.ops[i]));
        erase(box_of(list.ops[i]));
        apply(list.ops[i]);
      }
    }
  }
  std::memcpy(&gPrev, &list, sizeof(DrawList));
  gHasPrev = true;
}

}  // namespace tpms

#endif  // TPMS_ENABLE_DISPLAY
