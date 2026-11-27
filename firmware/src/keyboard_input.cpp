// Cardputer keyboard input — implementation (compile-gated).
#if TPMS_ENABLE_DISPLAY

#include "keyboard_input.h"

#include <M5Cardputer.h>

#include <cctype>

namespace tpms {
namespace {

// Host-tested rising-edge debouncer (core): level state in, one UiKey
// event per new press out.
KeyEdges gEdges;

}  // namespace

size_t keyboard_poll(UiKey* out, size_t max) {
  if (out == nullptr || max == 0) {
    return 0;
  }
  // M5Cardputer.update() = M5.update() + keyboard scan + KeysState build.
  M5Cardputer.update();
  const Keyboard_Class::KeysState& ks = M5Cardputer.Keyboard.keysState();

  bool up = false;
  bool down = false;
  bool left = false;
  bool right = false;
  const bool enter = ks.enter;
  bool esc = false;
  bool u_key = false;
  bool c_key = false;
  bool x_key = false;
  bool r_key = false;

  // Published KeysState (1.0.x) carries arrows and letters in `word`
  // (printable chars) and special keys as HID usage codes in `hid_keys`.
  // The arrow cluster is silkscreened on ; . , / ; the ESC/back key is `
  // (or HID ESC). Unknown input is ignored (accidental-input rule).
  // NOTE: the SDK master adds direct booleans (ks.up etc.); when the
  // registry publishes that line, prefer them over this mapping.
  for (const char ch : ks.word) {
    switch (std::tolower(static_cast<unsigned char>(ch))) {
      case ';':
        up = true;
        break;
      case '.':
        down = true;
        break;
      case ',':
        left = true;
        break;
      case '/':
        right = true;
        break;
      case '`':
        esc = true;
        break;
      case 'u':
        u_key = true;
        break;
      case 'c':
        c_key = true;
        break;
      case 'x':
        x_key = true;
        break;
      case 'r':
        r_key = true;
        break;
      default:
        break;
    }
  }
  for (const uint8_t hid : ks.hid_keys) {
    switch (hid) {
      case 0x52:  // HID usage: up arrow
        up = true;
        break;
      case 0x51:  // down arrow
        down = true;
        break;
      case 0x50:  // left arrow
        left = true;
        break;
      case 0x4F:  // right arrow
        right = true;
        break;
      case 0x29:  // escape
        esc = true;
        break;
      default:
        break;
    }
  }

  const UiKey key =
      gEdges.feed(up, down, left, right, enter, esc, u_key, c_key, x_key,
                  r_key);
  if (key == UiKey::none) {
    return 0;
  }
  out[0] = key;
  return 1;
}

}  // namespace tpms

#endif  // TPMS_ENABLE_DISPLAY
