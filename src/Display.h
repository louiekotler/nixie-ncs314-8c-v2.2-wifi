#pragma once

#include <Arduino.h>

#include "Glyphs.h"

namespace display {

void begin();

// Sets the glyph shown on one tube. Takes effect at the next refresh().
void setGlyph(uint8_t tube, uint8_t glyph);
void setAll(const uint8_t glyphs[NUM_TUBES]);
void blankAll();

void setDots(bool upper, bool lower);

// Shifts the current frame out to the drivers. Cheap to call often; it
// self-limits to REFRESH_INTERVAL_US. The registers latch, so a missed
// refresh holds the last frame rather than blanking the tubes.
void refresh();

// Forces a shift-out regardless of the refresh interval.
void refreshNow();

// Shifts a frame out immediately without touching the stored state. Safe to
// call from an interrupt, provided nothing else drives SPI.
void writeFrame(const uint8_t glyphs[NUM_TUBES], bool upperDot, bool lowerDot);

// True if the D8 strap reports HV5222 rather than HV5122.
bool isHV5222();

}  // namespace display
