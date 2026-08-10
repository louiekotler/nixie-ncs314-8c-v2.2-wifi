// Persisted settings. The RA4M1 emulates EEPROM over data flash with ~100k
// erase cycles, so we write one struct only when it actually changes, and
// never from the main loop.

#pragma once

#include <Arduino.h>

// Bump when the struct layout changes. A mismatch falls back to defaults,
// which clears stored WiFi credentials.
constexpr uint16_t CONFIG_VERSION = 2;

constexpr size_t SSID_MAX = 33;      // 32 chars + NUL
constexpr size_t PASSWORD_MAX = 64;  // 63 chars + NUL

// Data screens the right-hand tubes rotate through. Stored as a bitmask, so
// any subset can be enabled — including none, which leaves just the time.
enum DataScreen : uint8_t {
  SCREEN_TEMPERATURE = 1 << 0,
  SCREEN_AIR_QUALITY = 1 << 1,
  SCREEN_UV_INDEX = 1 << 2,
  SCREEN_WIND = 1 << 3,
  SCREEN_HUMIDITY = 1 << 4,
  SCREEN_ALL = 0x1F,
};

enum BacklightMode : uint8_t {
  BACKLIGHT_OFF = 0,
  BACKLIGHT_SOLID = 1,
  BACKLIGHT_CYCLE = 2,
  BACKLIGHT_SOLAR = 3,  // colour tracks the sun's elevation at our lat/lon
  BACKLIGHT_MODE_COUNT = 4,
};

struct Settings {
  char ssid[SSID_MAX];
  char password[PASSWORD_MAX];

  bool locationAuto;  // true = IP-geolocate, false = use the lat/lon below
  float latitude;
  float longitude;

  // Cached so local time survives a reboot with no network. Refreshed from
  // Open-Meteo's `utc_offset_seconds`, which is already DST-correct.
  int32_t utcOffsetSeconds;

  // Master illumination switch: tubes, separator dots and backlight.
  bool displayOn;
  uint8_t backlightMode;                        // BacklightMode
  uint8_t backlightR, backlightG, backlightB;   // used when BACKLIGHT_SOLID

  uint16_t antiPoisonIntervalMinutes;  // 0 disables
  uint16_t antiPoisonDurationSeconds;

  // Which data screens take part in the rotation, as DataScreen bits.
  uint8_t dataScreens;
};

// Loads settings from flash into `settings`. Falls back to defaults if the
// stored blob is missing, the wrong version, or fails its CRC. Returns true
// if valid stored settings were loaded.
bool configLoad();

// Writes `settings` to flash, but only if it differs from what is already
// stored. Returns true if a write actually happened.
bool configSave();

// Resets `settings` to defaults in RAM. Does not write to flash.
void configResetToDefaults();

// True once the user has supplied a WiFi SSID.
bool configHasCredentials();

extern Settings settings;
