#include "Display.h"

#include <SPI.h>

#include "Pins.h"

namespace display {
namespace {

constexpr uint32_t SPI_HZ = 2000000;
constexpr unsigned long REFRESH_INTERVAL_US = 16666;  // ~60 Hz

constexpr uint32_t UPPER_DOTS_MASK = 0x80000000;
constexpr uint32_t LOWER_DOTS_MASK = 0x40000000;

uint8_t g_glyphs[NUM_TUBES];
bool g_upperDots = false;
bool g_lowerDots = false;
bool g_hv5222 = false;
unsigned long g_lastRefreshUs = 0;

uint8_t reverseBits(uint8_t b) {
  b = static_cast<uint8_t>((b & 0xF0) >> 4 | (b & 0x0F) << 4);
  b = static_cast<uint8_t>((b & 0xCC) >> 2 | (b & 0x33) << 2);
  b = static_cast<uint8_t>((b & 0xAA) >> 1 | (b & 0x55) << 1);
  return b;
}

// Each 32-bit word drives three tubes: bits 0-9 / 10-19 / 20-29 are one-hot
// cathode selects, bits 30/31 are the separator dots.
uint32_t buildWord(uint8_t left, uint8_t middle, uint8_t right, bool upper,
                   bool lower) {
  uint32_t word = glyphMask(left) | (glyphMask(middle) << 10) |
                  (glyphMask(right) << 20);
  if (lower) word |= LOWER_DOTS_MASK;
  if (upper) word |= UPPER_DOTS_MASK;
  return word;
}

// HV5122 and HV5222 shift in opposite directions. Rather than rely on the
// Renesas SPI peripheral supporting LSBFIRST, we always drive MSBFIRST and
// reverse in software for the HV5222.
void writeWord(uint32_t word) {
  if (g_hv5222) {
    SPI.transfer(reverseBits(static_cast<uint8_t>(word)));
    SPI.transfer(reverseBits(static_cast<uint8_t>(word >> 8)));
    SPI.transfer(reverseBits(static_cast<uint8_t>(word >> 16)));
    SPI.transfer(reverseBits(static_cast<uint8_t>(word >> 24)));
  } else {
    SPI.transfer(static_cast<uint8_t>(word >> 24));
    SPI.transfer(static_cast<uint8_t>(word >> 16));
    SPI.transfer(static_cast<uint8_t>(word >> 8));
    SPI.transfer(static_cast<uint8_t>(word));
  }
}

}  // namespace

void begin() {
  pinMode(PIN_HV5222_STRAP, INPUT_PULLUP);
  g_hv5222 = digitalRead(PIN_HV5222_STRAP) == LOW;

  pinMode(PIN_LE, OUTPUT);
  digitalWrite(PIN_LE, HIGH);

  SPI.begin();
  blankAll();
  refreshNow();
}

void setGlyph(uint8_t tube, uint8_t glyph) {
  if (tube < NUM_TUBES) g_glyphs[tube] = glyph;
}

void setAll(const uint8_t glyphs[NUM_TUBES]) {
  memcpy(g_glyphs, glyphs, NUM_TUBES);
}

void blankAll() {
  memset(g_glyphs, GLYPH_BLANK, NUM_TUBES);
}

void setDots(bool upper, bool lower) {
  g_upperDots = upper;
  g_lowerDots = lower;
}

void writeFrame(const uint8_t glyphs[NUM_TUBES], bool upperDot, bool lowerDot) {
  SPI.beginTransaction(SPISettings(SPI_HZ, MSBFIRST, SPI_MODE2));
  digitalWrite(PIN_LE, LOW);

  // Word 2 goes out first — it travels furthest down the daisy chain.
  writeWord(buildWord(glyphs[TUBE_TEMP_TENS], glyphs[TUBE_TEMP_ONES],
                      glyphs[TUBE_SYMBOL], upperDot, lowerDot));
  writeWord(buildWord(glyphs[TUBE_MIN_ONES], glyphs[TUBE_SEC_TENS],
                      glyphs[TUBE_SEC_ONES], upperDot, lowerDot));
  writeWord(buildWord(glyphs[TUBE_HOUR_TENS], glyphs[TUBE_HOUR_ONES],
                      glyphs[TUBE_MIN_TENS], upperDot, lowerDot));

  digitalWrite(PIN_LE, HIGH);
  SPI.endTransaction();
}

void refreshNow() {
  g_lastRefreshUs = micros();
  writeFrame(g_glyphs, g_upperDots, g_lowerDots);
}

void refresh() {
  if (micros() - g_lastRefreshUs < REFRESH_INTERVAL_US) return;
  refreshNow();
}

bool isHV5222() { return g_hv5222; }

}  // namespace display
