#include "Buttons.h"

#include "Pins.h"

namespace buttons {
namespace {

constexpr unsigned long DEBOUNCE_MS = 30;
constexpr unsigned long LONG_PRESS_MS = 2000;

struct Button {
  uint8_t pin;
  bool pressed;
  bool longFired;
  unsigned long changedAt;
};

Button g_set{PIN_BUTTON_SET, false, false, 0};
Button g_up{PIN_BUTTON_UP, false, false, 0};
Button g_down{PIN_BUTTON_DOWN, false, false, 0};

// Updates debounced state. Sets `shortPress` on release before LONG_PRESS_MS,
// and `longPress` once the button has been held that long.
void update(Button &b, bool &shortPress, bool &longPress) {
  shortPress = false;
  longPress = false;

  const bool down = digitalRead(b.pin) == LOW;
  const unsigned long now = millis();

  if (down != b.pressed) {
    if (now - b.changedAt < DEBOUNCE_MS) return;
    b.changedAt = now;
    b.pressed = down;

    if (down) {
      b.longFired = false;
    } else if (!b.longFired) {
      shortPress = true;
    }
    return;
  }

  if (down && !b.longFired && now - b.changedAt >= LONG_PRESS_MS) {
    b.longFired = true;
    longPress = true;
  }
}

}  // namespace

void begin() {
  pinMode(PIN_BUTTON_SET, INPUT_PULLUP);
  pinMode(PIN_BUTTON_UP, INPUT_PULLUP);
  pinMode(PIN_BUTTON_DOWN, INPUT_PULLUP);
}

Event poll() {
  bool shortPress, longPress;

  update(g_set, shortPress, longPress);
  if (longPress) return EVENT_SET_LONG;

  update(g_up, shortPress, longPress);
  if (shortPress) return EVENT_UP_SHORT;

  update(g_down, shortPress, longPress);
  if (shortPress) return EVENT_DOWN_SHORT;

  return EVENT_NONE;
}

}  // namespace buttons
