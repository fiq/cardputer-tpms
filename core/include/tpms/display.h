// TPMS display layout composer — frozen contract (TPMS-003).
//
// Single source of truth for the 240x135 Cardputer layout: a pure function
// turns slot state plus the wheel assignment into a bounded list of draw
// operations. The device renderer executes the ops on M5GFX; the host
// preview tool renders the same ops to images for review. Nothing here
// touches hardware, and no layout decision lives anywhere else.
//
// Honesty rules carried from the core contracts: a field the frame did not
// carry renders the word "unavailable" (never a zero), measurement age and
// packet age are separate labelled values, states are words plus colours
// (never colour alone), signal strength appears only as a labelled hint
// beside the words "not identity", and controls are always visible on
// screen. Tyre battery voltage is the primary value (TPMS-BRIEF.md);
// pressure and temperature are secondary.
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
constexpr uint16_t kColorMissing = 0x9CF3;  // muted grey (missing/unassigned)
constexpr uint16_t kColorMuted = 0x9CF3;    // secondary text
constexpr uint16_t kColorBannerBg = 0x07FF; // cyan (pending/selected bar)
constexpr uint16_t kColorBannerText = 0x0000;

// Type hierarchy. The primary value (voltage) dominates so a missing or
// stale state can never be misread as zero (ui-information-architecture.md).
constexpr uint8_t kGridTitleSize = 1;    // wheel word + state word
constexpr uint8_t kGridValueSize = 2;    // primary value in a grid cell
constexpr uint8_t kDetailValueSize = 3;  // single-wheel large reading
constexpr uint8_t kDetailSecondSize = 2; // pressure / temperature on detail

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

constexpr size_t kMaxDrawOps = 72;

struct DrawList {
  DrawOp ops[kMaxDrawOps];
  size_t count;
};

// Compose the four-quadrant wheel grid. Quadrants are always titled by
// wheel position (FL/FR/RL/RR); an unbound quadrant carries the word
// unassigned and shows the next unseen sensor pseudonym as a candidate.
// `cursor_quadrant` draws a selection frame (keyboard navigation). A
// staged assignment renders a confirm/cancel banner in the footer.
void compose_grid(const SensorSlot* const* slots, uint8_t assigned_count,
                  const WheelAssignment& wheels, uint8_t cursor_quadrant,
                  uint32_t now_ms, DrawList* out);

// Compose the assignment view for one wheel: the candidate sensor rows
// (slot order, signal shown as a hint), the selected row inverted, the
// on-screen controls, and the not-identity words.
void compose_assign(const SensorSlot* const* slots, uint8_t assigned_count,
                    const WheelAssignment& wheels, uint8_t quadrant,
                    uint8_t candidate_row, uint32_t now_ms, DrawList* out);

// Compose the single-wheel detail view for one slot: voltage large,
// pressure and temperature, both ages, signal hint, counters, controls.
// An unbound slot is explicit about being unassigned.
void compose_detail(const SensorSlot* const* slots, uint8_t assigned_count,
                    const WheelAssignment& wheels, uint8_t slot_index,
                    uint32_t now_ms, DrawList* out);

// Human-readable age word: "<n>s", "<n>m" or "<n>h" (bounded, no heap).
// Renders "never" for kNeverAge.
constexpr uint32_t kNeverAge = 0xFFFFFFFF;
void format_age(uint32_t age_ms, char* out, size_t cap);

}  // namespace tpms
