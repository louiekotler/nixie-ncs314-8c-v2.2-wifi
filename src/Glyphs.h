// Tubes 1-8 are digit tubes (index 0-9 picks the cathode). Tube 9 is a symbol
// tube — an IN-19B here; see docs/hardware.md for its legend.

#pragma once

#include <Arduino.h>

constexpr uint8_t NUM_TUBES = 9;

// Write no cathode at all. Valid on every tube, digit or symbol.
constexpr uint8_t GLYPH_BLANK = 0xFF;

// IN-19B symbol tube cathodes, in index order: S F H V T A Ohm Hz, then two
// blanks. The lit letter says what the two digits to its left mean.
constexpr uint8_t SYMBOL_S = 0;   // wind speed, mph
constexpr uint8_t SYMBOL_F = 1;   // temperature, degrees Fahrenheit
constexpr uint8_t SYMBOL_H = 2;   // humidity, percent
constexpr uint8_t SYMBOL_V = 3;   // UV index
constexpr uint8_t SYMBOL_T = 4;
constexpr uint8_t SYMBOL_A = 5;   // air quality, US AQI
constexpr uint8_t SYMBOL_OHM = 6;
constexpr uint8_t SYMBOL_HZ = 7;

// Tube positions within the 9-glyph display buffer, left to right.
enum TubePosition : uint8_t {
  TUBE_HOUR_TENS = 0,
  TUBE_HOUR_ONES = 1,
  TUBE_MIN_TENS = 2,
  TUBE_MIN_ONES = 3,
  TUBE_SEC_TENS = 4,
  TUBE_SEC_ONES = 5,
  TUBE_TEMP_TENS = 6,
  TUBE_TEMP_ONES = 7,
  TUBE_SYMBOL = 8,
};

// One-hot cathode mask for a glyph. Blank (and any out-of-range index)
// produces 0, which lights nothing.
inline uint32_t glyphMask(uint8_t glyph) {
  return glyph < 10 ? (1UL << glyph) : 0UL;
}
