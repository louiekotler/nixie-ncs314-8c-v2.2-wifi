#pragma once

#include <Arduino.h>

#include "Glyphs.h"

namespace effects {

void begin();

// The Vegas protocol sweeps every tube through all ten cathodes in unison.
//
// Nixie cathodes that stay dark for long stretches accumulate sputtered metal
// from their lit neighbours and grow dim and blotchy — "cathode poisoning".
// Running every digit regularly burns that deposit back off and keeps the
// tubes even. The name is cosmetic: it spins at a constant speed and then
// brakes into its landing, like a slot machine coming to rest.
void vegasStart();
bool vegasActive();

// Overlays the sweep onto `glyphs`. Does nothing once the sweep has finished,
// so the caller's own digits show through.
void vegasApply(uint8_t glyphs[NUM_TUBES]);

// Drives the RGB backlight according to the current settings.
void updateBacklight();

}  // namespace effects
