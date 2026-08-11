// Drives the tubes from a hardware timer instead of the main loop.
//
// WiFiS3 busy-waits inside its modem layer with no yield hook, for up to ten
// seconds, so a loop-driven display visibly stops during network work. A timer
// interrupt runs regardless of what the loop is doing, which is the only way
// to guarantee the clock never appears to stall.
//
// The interrupt owns the six time digits and the dots, deriving them from the
// same millis() anchor TimeSource uses. The loop owns everything else and
// hands it over as a frame: a stale temperature nobody notices, a stopped
// clock everybody does.

#pragma once

#include <Arduino.h>

#include "Glyphs.h"

namespace face {

// How long each data screen holds, in whole seconds so the rotation lands on
// a second boundary alongside the digits.
constexpr uint32_t PANEL_DWELL_SECONDS = 5;
constexpr uint8_t MAX_PANEL_ENTRIES = 8;

// One data screen: two digits and the symbol tube that names their unit.
struct PanelEntry {
  uint8_t tens;
  uint8_t ones;
  uint8_t symbol;
};

void begin();

// Publishes the readings available to the rotation. The interrupt chooses
// between them from the same second it renders the digits from, so the panel
// changes on the beat rather than whenever the loop last ran.
void setPanel(const PanelEntry *entries, uint8_t count);

// Publishes the loop's view of the display. The interrupt overwrites the time
// digits and dots unless `loopOwnsAll` is set, which the self-test and the
// Vegas sweep use to drive every tube themselves.
void setFrame(const uint8_t glyphs[NUM_TUBES], bool upperDot, bool lowerDot,
              bool loopOwnsAll);

bool isRunning();

#ifdef DEBUG_SERIAL
// Longest observed gap between interrupt ticks, in ms. Proves whether blocking
// work in the loop can still stall the display.
uint32_t worstTickGapMs();
void resetWorstTickGap();
#endif

}  // namespace face
