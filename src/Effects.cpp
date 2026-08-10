#include "Effects.h"

#include "Config.h"
#include "Net.h"
#include "Pins.h"
#include "SolarColor.h"
#include "TimeSource.h"

namespace effects {
namespace {

// How long each digit stays lit while spinning. Nixie cathodes need time to
// ionize, and old or poisoned ones need more — below about 100 ms they simply
// fail to strike, which both looks like flickering gaps and defeats the point
// of the sweep. Raise this if any digit still drops out.
constexpr unsigned long VEGAS_DWELL_MS = 150;

// The sweep runs at a constant speed, then brakes into its landing.
constexpr unsigned long VEGAS_BRAKE_MS = 1800;

constexpr unsigned long BACKLIGHT_CYCLE_PERIOD_MS = 60000;
constexpr unsigned long BACKLIGHT_UPDATE_MS = 20;
constexpr unsigned long SOLAR_UPDATE_MS = 5000;

bool g_vegasActive = false;
unsigned long g_vegasStartMs = 0;
unsigned long g_vegasSpinMs = 0;
unsigned long g_vegasCruiseMs = 0;
unsigned long g_vegasBrakeMs = 0;

// Digits advanced `elapsed` into the sweep: a constant rate while cruising,
// then a linear ramp to a standstill while braking.
uint32_t reelStep(unsigned long elapsed) {
  if (elapsed <= g_vegasCruiseMs) return elapsed / VEGAS_DWELL_MS;

  const float q =
      static_cast<float>(elapsed - g_vegasCruiseMs) / g_vegasBrakeMs;
  const float braked = (q - q * q * 0.5f) * g_vegasBrakeMs / VEGAS_DWELL_MS;
  return g_vegasCruiseMs / VEGAS_DWELL_MS + static_cast<uint32_t>(braked);
}

unsigned long g_lastBacklightMs = 0;

void writeRgb(uint8_t r, uint8_t g, uint8_t b) {
  analogWrite(PIN_LED_RED, r);
  analogWrite(PIN_LED_GREEN, g);
  analogWrite(PIN_LED_BLUE, b);
}

// Position around a 6-segment RGB colour wheel, 0..1535.
void wheelColor(uint16_t pos, uint8_t &r, uint8_t &g, uint8_t &b) {
  const uint8_t segment = pos / 256;
  const uint8_t offset = pos % 256;
  const uint8_t rise = offset;
  const uint8_t fall = 255 - offset;

  switch (segment) {
    case 0:  r = 255;  g = rise; b = 0;    break;
    case 1:  r = fall; g = 255;  b = 0;    break;
    case 2:  r = 0;    g = 255;  b = rise; break;
    case 3:  r = 0;    g = fall; b = 255;  break;
    case 4:  r = rise; g = 0;    b = 255;  break;
    default: r = 255;  g = 0;    b = fall; break;
  }
}

}  // namespace

void begin() {
  pinMode(PIN_LED_RED, OUTPUT);
  pinMode(PIN_LED_GREEN, OUTPUT);
  pinMode(PIN_LED_BLUE, OUTPUT);
  writeRgb(0, 0, 0);
}

void vegasStart() {
  if (g_vegasActive) return;

  // One full pass through all ten cathodes is the floor, however short the
  // configured duration, or the sweep does no good.
  const unsigned long totalMs = settings.antiPoisonDurationSeconds * 1000UL;
  const unsigned long minSpin = 10 * VEGAS_DWELL_MS;
  g_vegasSpinMs = totalMs > minSpin ? totalMs : minSpin;

  g_vegasBrakeMs = min(VEGAS_BRAKE_MS, g_vegasSpinMs / 3);
  g_vegasCruiseMs = g_vegasSpinMs - g_vegasBrakeMs;

  g_vegasStartMs = millis();
  g_vegasActive = true;
}

bool vegasActive() { return g_vegasActive; }

void vegasApply(uint8_t glyphs[NUM_TUBES]) {
  if (!g_vegasActive) return;

  const unsigned long elapsed = millis() - g_vegasStartMs;
  if (elapsed >= g_vegasSpinMs) {
    g_vegasActive = false;  // caller's glyphs show through again
    return;
  }

  const uint8_t digit = static_cast<uint8_t>(reelStep(elapsed) % 10);
  for (uint8_t tube = 0; tube < NUM_TUBES; tube++) glyphs[tube] = digit;
}

void updateBacklight() {
  if (millis() - g_lastBacklightMs < BACKLIGHT_UPDATE_MS) return;
  g_lastBacklightMs = millis();

  // The display switch is a master off for every light on the board, and
  // setup mode blanks the tubes, so the backlight goes with them.
  if (!settings.displayOn || net::mode() == net::MODE_ACCESS_POINT) {
    writeRgb(0, 0, 0);
    return;
  }

  switch (settings.backlightMode) {
    case BACKLIGHT_OFF:
      writeRgb(0, 0, 0);
      break;

    case BACKLIGHT_SOLID:
      writeRgb(settings.backlightR, settings.backlightG, settings.backlightB);
      break;

    case BACKLIGHT_CYCLE: {
      const uint32_t phase = millis() % BACKLIGHT_CYCLE_PERIOD_MS;
      const uint16_t pos = (phase * 1536UL) / BACKLIGHT_CYCLE_PERIOD_MS;
      uint8_t r, g, b;
      wheelColor(pos, r, g, b);
      writeRgb(r, g, b);
      break;
    }

    case BACKLIGHT_SOLAR: {
      const uint32_t epoch = timesource::epochUtc();
      if (epoch == 0) {  // no clock yet, so no sun position
        writeRgb(0, 0, 0);
        break;
      }
      // The sun moves at most a quarter degree a minute, so recomputing every
      // few seconds is already far finer than the colour can visibly change.
      static bool haveSolar = false;
      static unsigned long lastSolarMs = 0;
      static solarcolor::Rgb cached{0, 0, 0};

      if (!haveSolar || millis() - lastSolarMs >= SOLAR_UPDATE_MS) {
        lastSolarMs = millis();
        haveSolar = true;
        cached = solarcolor::colorFor(epoch, settings.latitude,
                                      settings.longitude);
      }
      writeRgb(cached.r, cached.g, cached.b);
      break;
    }

    default:
      break;
  }
}

}  // namespace effects
