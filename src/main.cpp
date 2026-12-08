// Nixie clock: GRA & AFCH NCS314-8C v2.2 shield on an Arduino UNO R4 WiFi.
// Shows local time and local temperature, both sourced over WiFi.

#include <Arduino.h>
#ifdef DEBUG_SERIAL
#include <WiFiS3.h>
#endif

#include "Buttons.h"
#include "CaptivePortal.h"
#include "Config.h"
#include "Diag.h"
#include "Discovery.h"
#include "Display.h"
#include "Effects.h"
#include "Face.h"
#include "Glyphs.h"
#include "Log.h"
#include "Net.h"
#include "SelfTest.h"
#include "SolarColor.h"
#include "TimeSource.h"
#include "Weather.h"
#include "WebConfig.h"

namespace {

// Boot retries for a few minutes to ride out a router that is still coming
// up. Later retries from setup mode take the access point down while they
// run, so they make a single attempt.
constexpr uint8_t BOOT_CONNECT_ATTEMPTS = 6;
constexpr uint8_t RETRY_CONNECT_ATTEMPTS = 1;

// How long setup mode must sit untouched before trying the network again.
constexpr unsigned long SETUP_IDLE_RETRY_MS = 5UL * 60 * 1000;

int8_t g_lastVegasMinute = -1;
unsigned long g_setupEnteredMs = 0;

void enterSetupMode() {
  discovery::stop();
  net::startAccessPoint();
  webconfig::begin();
  captive::begin();
  g_setupEnteredMs = millis();
}

// Joins the network and pulls everything down, or falls back to setup mode.
// NTP goes first: geolocation and the weather fetch both prefer TLS, and
// certificate validation needs the clock to be right.
void bringOnline(uint8_t attempts, diag::Trigger trigger) {
  diag::Join join;
  const bool joined = net::connectStation(attempts, join);
  diag::recordJoin(trigger,
                   joined                   ? diag::OUTCOME_JOINED
                   : configHasCredentials() ? diag::OUTCOME_FAILED
                                            : diag::OUTCOME_NO_CREDENTIALS,
                   join);
  if (!joined) {
    enterSetupMode();
    return;
  }

  captive::stop();  // only meaningful while we are the access point

  timesource::syncFromNtp();
  if (settings.locationAuto && weather::geolocate()) configSave();
  weather::fetchNow();
  webconfig::begin();
  discovery::begin();
}

// Setup mode is a fallback, not a destination. With credentials stored, a
// power cut that outlasts the router's reboot, or a knock on SET, would
// otherwise leave the clock blank until someone notices. Waits while anyone
// is using the setup page, since a retry takes the access point down.
void maybeRetryFromSetup() {
  if (net::mode() != net::MODE_ACCESS_POINT) return;
  if (!configHasCredentials()) return;

  const unsigned long now = millis();
  if (now - g_setupEnteredMs < SETUP_IDLE_RETRY_MS) return;
  const unsigned long lastRequest = webconfig::lastRequestMs();
  if (lastRequest != 0 && now - lastRequest < SETUP_IDLE_RETRY_MS) return;

  LOG("[main] setup mode idle, retrying the network");
  bringOnline(RETRY_CONNECT_ATTEMPTS, diag::TRIGGER_SETUP_RETRY);
}

// The two right-hand digit tubes plus the symbol tube form a data panel: the
// lit letter says what the digits mean.
struct Panel {
  uint8_t bit;  // DataScreen
  uint8_t symbol;
  weather::Reading (*read)();
};

const Panel PANELS[] = {
    {SCREEN_TEMPERATURE, SYMBOL_F, weather::temperatureF},
    {SCREEN_AIR_QUALITY, SYMBOL_A, weather::airQuality},
    {SCREEN_UV_INDEX, SYMBOL_V, weather::uvIndex},
    {SCREEN_WIND, SYMBOL_S, weather::windMph},
    {SCREEN_HUMIDITY, SYMBOL_H, weather::humidity},
};
constexpr uint8_t PANEL_COUNT = sizeof(PANELS) / sizeof(PANELS[0]);

// Hands the interrupt every screen the user enabled that currently has data,
// so a failed endpoint drops out of the rotation rather than showing blanks.
void publishPanel() {
  face::PanelEntry entries[PANEL_COUNT];
  uint8_t count = 0;

  for (uint8_t i = 0; i < PANEL_COUNT; i++) {
    if (!(settings.dataScreens & PANELS[i].bit)) continue;
    const weather::Reading r = PANELS[i].read();
    if (!r.valid) continue;

    // Only two digits are available. Negatives blank the tens tube and values
    // above 99 pin there, which matters most for AQI in wildfire season.
    const int shown = constrain(r.value, -9, 99);
    const int magnitude = abs(shown);

    entries[count].tens = shown < 0 ? GLYPH_BLANK : magnitude / 10;
    entries[count].ones = magnitude % 10;
    entries[count].symbol = PANELS[i].symbol;
    count++;
  }

  face::setPanel(entries, count);
}

// Fills the tube buffer from the current time and the rotating data panel.
void composeDisplay(uint8_t glyphs[NUM_TUBES]) {
  if (!settings.displayOn) {
    memset(glyphs, GLYPH_BLANK, NUM_TUBES);
    return;
  }

  // Blank the tubes in setup mode. The backlight goes dark too, leaving the
  // fast-flashing dots as the only sign of what the clock is doing.
  if (net::mode() == net::MODE_ACCESS_POINT) {
    memset(glyphs, GLYPH_BLANK, NUM_TUBES);
    return;
  }

  const timesource::LocalTime t = timesource::now();
  if (t.valid) {
    glyphs[TUBE_HOUR_TENS] = t.hour12 / 10;
    glyphs[TUBE_HOUR_ONES] = t.hour12 % 10;
    glyphs[TUBE_MIN_TENS] = t.minute / 10;
    glyphs[TUBE_MIN_ONES] = t.minute % 10;
    glyphs[TUBE_SEC_TENS] = t.second / 10;
    glyphs[TUBE_SEC_ONES] = t.second % 10;
  } else {
    for (uint8_t i = TUBE_HOUR_TENS; i <= TUBE_SEC_ONES; i++) {
      glyphs[i] = GLYPH_BLANK;
    }
  }

}

bool dotsLit() {
  if (!settings.displayOn) return false;

  // Flash quickly in setup mode so it is obvious across the room.
  if (net::mode() == net::MODE_ACCESS_POINT) return (millis() / 250) % 2 == 0;

  const timesource::LocalTime t = timesource::now();
  return t.valid && t.second % 2 == 0;
}

// Fires on the clock rather than on elapsed time: at every minute divisible by
// the configured interval, so a setting of 10 runs at :00, :10, :20 and so on.
void maybeRunVegas() {
  if (settings.antiPoisonIntervalMinutes == 0) return;
  if (net::mode() == net::MODE_ACCESS_POINT) return;
  if (!settings.displayOn || effects::vegasActive()) return;

  const timesource::LocalTime t = timesource::now();
  if (!t.valid) return;
  if (t.minute % settings.antiPoisonIntervalMinutes != 0) return;

  // The minute stays divisible for a full 60 seconds; only take the first.
  if (t.minute == g_lastVegasMinute) return;
  g_lastVegasMinute = t.minute;

  // A sweep started by hand already covers this slot.
  if (effects::vegasActive()) return;

  LOG("[vegas] scheduled sweep at %02u:%02u:%02u", t.hour12, t.minute,
      t.second);
  effects::vegasStart();
}

// Runs the sweep on request, ignoring the schedule but not the tube switch —
// "tubes off" should never light them.
void requestVegas() {
  if (!settings.displayOn) {
    LOG("[vegas] ignored, tubes are off");
    return;
  }
  LOG("[vegas] manual sweep");
  effects::vegasStart();
}

#ifdef DEBUG_SERIAL
// 't' runs the hardware self-test; any other byte dumps current state.
void handleSerialCommand() {
  if (!Serial.available()) return;
  bool test = false;
  while (Serial.available()) {
    if (Serial.read() == 't') test = true;
  }
  if (test) {
    selftest::run();
    return;
  }

  const timesource::LocalTime t = timesource::now();
  char clock[16] = "not set";
  if (t.valid) {
    snprintf(clock, sizeof(clock), "%02u:%02u:%02u", t.hour12, t.minute,
             t.second);
  }

  LOG("--- status ---");
  LOG("time      %s", clock);
  const weather::Reading temp = weather::temperatureF();
  const weather::Reading aqi = weather::airQuality();
  const weather::Reading uv = weather::uvIndex();
  const weather::Reading wind = weather::windMph();
  LOG("weather   %dF %s / aqi %d %s / uv %d %s / wind %d mph %s",
      temp.value, temp.valid ? "ok" : "--", aqi.value, aqi.valid ? "ok" : "--",
      uv.value, uv.valid ? "ok" : "--", wind.value, wind.valid ? "ok" : "--");
  LOG("epoch     %lu.%03u clock / %lu wifi",
      static_cast<unsigned long>(timesource::epochUtc()),
      timesource::epochMillis(),
      static_cast<unsigned long>(WiFi.getTime()));
  LOG("utcoffset %ld", static_cast<long>(settings.utcOffsetSeconds));
  {
    const uint32_t e = timesource::epochUtc();
    const solarcolor::Rgb c =
        solarcolor::colorFor(e, settings.latitude, settings.longitude);
    LOG("solar     elev %s deg  rgb %u,%u,%u",
        String(solarcolor::elevationDeg(e, settings.latitude,
                                        settings.longitude), 2).c_str(),
        c.r, c.g, c.b);
  }
  LOG("location  %s,%s", String(settings.latitude, 4).c_str(),
      String(settings.longitude, 4).c_str());
  LOG("net       %s", net::mode() == net::MODE_ACCESS_POINT ? "setup AP"
                      : net::isConnected()                  ? "connected"
                                                            : "offline");
  LOG("ip        %s", net::ipAddress().c_str());
  LOG("transport %s", net::usingTls() ? "https" : "http (tls failed)");
  LOG("ntp       %s", timesource::everSynced() ? "synced" : "never");
  LOG("ds3231    %s", timesource::hasDs3231() ? "present" : "absent");
  LOG("driver    %s", display::isHV5222() ? "HV5222" : "HV5122");
  LOG("face      %s, worst tick gap %lu ms",
      face::isRunning() ? "timer" : "loop only",
      static_cast<unsigned long>(face::worstTickGapMs()));
  face::resetWorstTickGap();
}
#endif

void handleButtons() {
  switch (buttons::poll()) {
    case buttons::EVENT_SET_LONG:
      LOG("[main] entering setup mode");
      diag::recordSetupButton();
      enterSetupMode();
      break;

    case buttons::EVENT_UP_SHORT:
      settings.displayOn = !settings.displayOn;
      configSave();
      break;

    case buttons::EVENT_DOWN_SHORT:
      settings.backlightMode =
          (settings.backlightMode + 1) % BACKLIGHT_MODE_COUNT;
      configSave();
      break;

    default:
      break;
  }
}

// Publishes the loop's view of the display. The timer interrupt keeps the
// time digits moving on its own; anything that drives every tube itself says
// so, and the interrupt then replays this frame verbatim.
void publishFrame() {
  publishPanel();

  uint8_t glyphs[NUM_TUBES];
  composeDisplay(glyphs);

  const bool sweeping = effects::vegasActive();
  effects::vegasApply(glyphs);

  const bool loopOwnsAll = sweeping || !settings.displayOn ||
                           net::mode() == net::MODE_ACCESS_POINT;

  const bool dots = dotsLit();
  face::setFrame(glyphs, dots, dots, loopOwnsAll);
}

}  // namespace

void setup() {
  LOG_BEGIN();
  LOG("[main] NCS314-8C nixie clock");
  diag::begin();

  buttons::begin();
  effects::begin();
  display::begin();
  LOG("[main] driver: %s", display::isHV5222() ? "HV5222" : "HV5122");

  // Call this outside LOG(): the macro vanishes in release builds, taking any
  // side effect in its arguments with it.
  const bool settingsLoaded = configLoad();
  LOG("[main] %s", settingsLoaded ? "settings loaded"
                                  : "no valid settings, using defaults");

  timesource::begin();
  net::begin();

  face::begin();
  bringOnline(BOOT_CONNECT_ATTEMPTS, diag::TRIGGER_BOOT);
}

void loop() {
  net::poll();
  captive::poll();
  discovery::poll();
  webconfig::poll();
  IF_DEBUG(handleSerialCommand());
  handleButtons();

  if (webconfig::vegasRequested()) requestVegas();
  if (webconfig::testRequested()) selftest::run();

  maybeRetryFromSetup();

  if (webconfig::restartRequested()) {
    LOG("[main] settings changed, reconnecting");
    bringOnline(BOOT_CONNECT_ATTEMPTS, diag::TRIGGER_FORM);
  }

  // Blocking work would freeze the sweep mid-flight. It cannot start during a
  // fetch anyway, the loop being blocked, so deferring is enough.
  if (!effects::vegasActive()) {
    timesource::poll();
    weather::poll();
  }
  maybeRunVegas();
  effects::updateBacklight();

  publishFrame();
}
