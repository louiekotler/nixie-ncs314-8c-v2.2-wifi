// Backlight colour driven by where the sun is in the sky.
//
// Elevation is normalised against the day's own extremes — solar noon and
// solar midnight for this latitude and date — so the full colour range is used
// wherever the clock is and whatever the season. Daytime runs red through
// orange to yellow as the sun climbs; night runs red through purple to blue as
// it sinks.
//
// The position maths is the standard NOAA solar calculation:
// https://gml.noaa.gov/grad/solcalc/solareqns.PDF

#pragma once

#include <Arduino.h>

namespace solarcolor {

struct Rgb {
  uint8_t r;
  uint8_t g;
  uint8_t b;
};

// Sun's elevation above the horizon, in degrees. Negative below it.
float elevationDeg(uint32_t epochUtc, float latitude, float longitude);

Rgb colorFor(uint32_t epochUtc, float latitude, float longitude);

}  // namespace solarcolor
