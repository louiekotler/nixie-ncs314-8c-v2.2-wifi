#include "SelfTest.h"

#include <Arduino.h>

#include "Display.h"
#include "Glyphs.h"
#include "Log.h"
#include "Pins.h"

namespace selftest {
namespace {

constexpr unsigned long BACKLIGHT_STEP_MS = 2500;
constexpr unsigned long DIGIT_STEP_MS = 1200;
constexpr unsigned long TUBE_STEP_MS = 1000;

void showAll(uint8_t glyph) {
  for (uint8_t t = 0; t < NUM_TUBES; t++) display::setGlyph(t, glyph);
  display::refreshNow();
}

// The vendor's pin names and its own source comments disagree about which
// channel is which, so the test names the pin and lets the observer name the
// colour they actually see.
void backlightStep(const char *pinName, uint8_t pin) {
  analogWrite(PIN_LED_RED, 0);
  analogWrite(PIN_LED_GREEN, 0);
  analogWrite(PIN_LED_BLUE, 0);
  analogWrite(pin, 255);
  LOG("[test] backlight: %s only  -- what colour do you see?", pinName);
  delay(BACKLIGHT_STEP_MS);
}

}  // namespace

void run() {
  LOG("[test] starting; driver is %s",
      display::isHV5222() ? "HV5222" : "HV5122");

  backlightStep("D9 (named RedLedPin)", PIN_LED_RED);
  backlightStep("D6 (named GreenLedPin)", PIN_LED_GREEN);
  backlightStep("D3 (named BlueLedPin)", PIN_LED_BLUE);
  analogWrite(PIN_LED_RED, 0);
  analogWrite(PIN_LED_GREEN, 0);
  analogWrite(PIN_LED_BLUE, 0);

  display::setDots(false, false);
  display::blankAll();
  display::refreshNow();
  delay(1000);

  // Every tube on the same digit. A tube dark for one digit but lit for others
  // has a dead cathode; a tube dark throughout is dead, unseated, or unwired.
  for (uint8_t digit = 0; digit <= 9; digit++) {
    LOG("[test] all tubes: %u", digit);
    showAll(digit);
    delay(DIGIT_STEP_MS);
  }

  // One tube at a time, so a dark tube can't hide behind its neighbours.
  for (uint8_t tube = 0; tube < NUM_TUBES; tube++) {
    display::blankAll();
    display::setGlyph(tube, 8);
    display::refreshNow();
    LOG("[test] tube %u alone (position %u from the left)", tube + 1, tube + 1);
    delay(TUBE_STEP_MS);
  }

  LOG("[test] dots on");
  display::blankAll();
  display::setDots(true, true);
  display::refreshNow();
  delay(2000);

  display::setDots(false, false);
  LOG("[test] done");
}

}  // namespace selftest
