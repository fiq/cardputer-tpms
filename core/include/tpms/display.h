// TPMS display layout composer — frozen contract (TPMS-003, journey IA v2).
//
// Single source of truth for the 240x135 Cardputer layout: pure functions
// turn slot state plus the wheel assignment into bounded draw-op lists.
// The device renderer executes the ops on M5GFX; the host preview tool
// renders the same ops for review. Nothing here touches hardware.
//
// Honesty rules: a field the frame did not carry renders the word
// "unavailable" (never a zero); measurement age and packet age are
// separate labelled values; states are words plus colours (never colour
// alone); signal strength appears only as a bar + dBm + the word "hint";
// unassigned wheels in COMPARE are empty outlines and NEVER show a
// candidate sensor; tyre battery voltage is the primary value (brief).
#pragma once

#include <cstddef>
#include <cstdint>

#include "tpms/state.h"
#include "tpms/wheels.h"

namespace tpms {

// Screen geometry (ST7789 landscape). Font metric: size 1 is 6x8 px per
// character, size s scales both by s.
constexpr int16_t kScreenWidth = 240;
constexpr int16_t kScreenHeight = 135;

// RGB565 palette. Bright saturated colours on black for outdoor legibility;
// every colour is paired with a word, never used alone.
constexpr uint16_t kColorBg = 0x0000;       // black
constexpr uint16_t kColorLabel = 0xFFFF;    // white (titles, values)
constexpr uint16_t kColorFresh = 0x37E0;    // green
constexpr uint16_t kColorStale = 0xFD20;    // amber
constexpr uint16_t kColorMissing = 0xBDF7;  // light grey (missing/unassigned)
constexpr uint16_t kColorMuted = 0x9CF3;    // secondary text
constexpr uint16_t kColorBannerBg = 0x07FF; // cyan (selected row / banner)
constexpr uint16_t kColorBannerText = 0x0000;

// Type hierarchy. The primary value (voltage) dominates so a missing or
// stale state can never be misread as zero.
constexpr uint8_t kGridTitleSize = 1;    // headers, state words, meta
constexpr uint8_t kGridValueSize = 2;    // primary value in a grid cell
constexpr uint8_t kDetailValueSize = 3;  // single-wheel large reading
constexpr uint8_t kDetailSecondSize = 2; // pressure / temperature on wheel
// DISCOVER rows render their primary line (name, state word, wheel word)
// at 2x for legibility on the 240x135 panel; the signal hint and ages
// stay size-1 meta on the row's second line (illegibility fix, 2026-12-05).
constexpr uint8_t kDiscoverRowSize = 2;

// No cursor highlight (serial-only use); otherwise the quadrant ordinal.
constexpr uint8_t kNoCursor = 0xFF;

enum class DrawKind : uint8_t { rect, text };

struct DrawOp {
  DrawKind kind;
  int16_t x;
  int16_t y;
  int16_t w;  // rect size; text estimated w = 6*size*len (renderer)
  int16_t h;  // rect size; text estimated h = 8*size (renderer)
  uint16_t color;
  uint8_t text_size;  // font scale for text ops
  char text[36];      // NUL-terminated; keep lines <= 35 chars
};

constexpr size_t kMaxDrawOps = 96;

struct DrawList {
  DrawOp ops[kMaxDrawOps];
  size_t count;
};

// Rows shared by every composer: `rows` are the occupied registry rows
// in index order (the listing), `row_indices[p]` the registry index of
// row p (bindings address indices), `row_count` their number.
//
// DISCOVER: the stable candidate list — three visible rows in first-
// sighting index order (NEVER signal-sorted), an N MORE count when more
// rows exist, cursor scrolling across the whole list, a strongest marker
// on the strongest nearby row (smoothed RSSI, display only), and the
// wheel word ONLY on rows the operator explicitly bound (RC1; narrows
// TPMS-003 D1 because the registry now lists bound rows too — an
// operator-made fact, never an inference). `selected` is a list
// position; `strongest` a list position or kNoCursor. Each row is two
// lines: a kDiscoverRowSize primary line (name, marker, state word,
// wheel word) and a size-1 meta line (signal hint, ages) 18px below it.
constexpr uint8_t kDiscoverVisibleRows = 3;
constexpr int16_t kDiscoverFirstRowY = 16;  // primary line of row 0
constexpr int16_t kDiscoverRowStride = 32;   // px between row origins
void compose_discover(const SensorSlot* const* rows,
                      const uint8_t* row_indices, uint8_t row_count,
                      const WheelAssignment& wheels, uint8_t selected,
                      uint8_t strongest, uint32_t now_ms, DrawList* out);

// ASSIGN: "which wheel is S<index>?" — car glyph with four wheel boxes
// (front at top), `wheel_cursor` highlighted, the candidate's signal as
// a bar + hint, and the two-enter staging banner. `candidate` is a list
// position.
void compose_assign(const SensorSlot* const* rows, const uint8_t* row_indices,
                    uint8_t row_count, uint8_t candidate, uint8_t wheel_cursor,
                    uint32_t now_ms, DrawList* out);

// BIG (the focused sensor view, WHEEL screen): one sensor — voltage
// primary (size 3), pressure and temperature size 2, both ages, signal
// hint, counters. Reached from DISCOVER (bound row), COMPARE (bound
// wheel) or the console. `position` is a list position.
void compose_wheel(const SensorSlot* const* rows, const uint8_t* row_indices,
                   uint8_t row_count, const WheelAssignment& wheels,
                   uint8_t position, uint32_t now_ms, DrawList* out);

// COMPARE: car-oriented four-wheel grid. Unassigned wheels are empty
// outlines with the word unassigned and NEVER a sensor pseudonym.
void compose_compare(const SensorSlot* const* rows, const uint8_t* row_indices,
                     uint8_t row_count, const WheelAssignment& wheels,
                     uint8_t cursor_quadrant, uint32_t now_ms, DrawList* out);

// DIAG: honest advanced-diagnostics status. `session_enabled` is the
// bounded session state; `keyboard_present` shows the unverified-driver
// word. Nothing here implies a working radio step.
void compose_diag(bool session_enabled, bool keyboard_present, DrawList* out);

// Staged-binding banner (shared by every screen): wheel, slot, and the
// words confirm and cancel with the keys that resolve it.
void add_pending_banner(const WheelAssignment& wheels, DrawList* out);

// Staged slot-release banner (operator-controlled candidate management).
void add_release_banner(uint8_t registry_index, DrawList* out);

// Signal bars: four monotonic-height rects (contextual, never identity).
void add_signal_bars(DrawList* list, int16_t x, int16_t y, int16_t rssi_dbm);

// Human-readable age word: "<n>s", "<n>m" or "<n>h" (bounded, no heap).
// Renders "never" for kNeverAge.
constexpr uint32_t kNeverAge = 0xFFFFFFFF;
void format_age(uint32_t age_ms, char* out, size_t cap);

}  // namespace tpms
