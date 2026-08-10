#include "Config.h"

#include <EEPROM.h>

Settings settings;

namespace {

constexpr uint32_t CONFIG_MAGIC = 0x4E495831;  // "NIX1"
constexpr int CONFIG_ADDR = 0;

// Seattle, WA — used until the device geolocates or the user overrides it.
constexpr float DEFAULT_LATITUDE = 47.6062f;
constexpr float DEFAULT_LONGITUDE = -122.3321f;
constexpr int32_t DEFAULT_UTC_OFFSET = -8 * 3600;  // PST; corrected on first fetch

struct StoredConfig {
  uint32_t magic;
  uint16_t version;
  uint16_t crc;  // CCITT-16 over everything after this field
  Settings settings;
};


uint16_t crc16(const uint8_t *data, size_t len) {
  uint16_t crc = 0xFFFF;
  for (size_t i = 0; i < len; i++) {
    crc ^= static_cast<uint16_t>(data[i]) << 8;
    for (uint8_t bit = 0; bit < 8; bit++) {
      crc = (crc & 0x8000) ? static_cast<uint16_t>((crc << 1) ^ 0x1021)
                           : static_cast<uint16_t>(crc << 1);
    }
  }
  return crc;
}

uint16_t settingsCrc(const Settings &s) {
  return crc16(reinterpret_cast<const uint8_t *>(&s), sizeof(s));
}


}  // namespace

void configResetToDefaults() {
  settings = Settings{};
  settings.ssid[0] = '\0';
  settings.password[0] = '\0';
  settings.locationAuto = true;
  settings.latitude = DEFAULT_LATITUDE;
  settings.longitude = DEFAULT_LONGITUDE;
  settings.utcOffsetSeconds = DEFAULT_UTC_OFFSET;
  settings.displayOn = true;
  settings.backlightMode = BACKLIGHT_SOLAR;
  settings.backlightR = 255;
  settings.backlightG = 40;
  settings.backlightB = 0;
  settings.antiPoisonIntervalMinutes = 10;
  settings.antiPoisonDurationSeconds = 10;
  settings.dataScreens = SCREEN_ALL;
}

bool configLoad() {
  StoredConfig stored;
  EEPROM.get(CONFIG_ADDR, stored);

  const bool valid = stored.magic == CONFIG_MAGIC &&
                     stored.version == CONFIG_VERSION &&
                     stored.crc == settingsCrc(stored.settings);

  if (!valid) {
    configResetToDefaults();
    return false;
  }

  settings = stored.settings;

  // Guard against a corrupt-but-CRC-valid blob leaving unterminated strings.
  settings.ssid[SSID_MAX - 1] = '\0';
  settings.password[PASSWORD_MAX - 1] = '\0';
  return true;
}

bool configSave() {
  StoredConfig existing;
  EEPROM.get(CONFIG_ADDR, existing);

  StoredConfig fresh;
  fresh.magic = CONFIG_MAGIC;
  fresh.version = CONFIG_VERSION;
  fresh.settings = settings;
  fresh.crc = settingsCrc(fresh.settings);

  // Flash wear: skip the write entirely when nothing changed.
  if (memcmp(&existing, &fresh, sizeof(StoredConfig)) == 0) {
    return false;
  }

  EEPROM.put(CONFIG_ADDR, fresh);
  return true;
}

bool configHasCredentials() { return settings.ssid[0] != '\0'; }
