#include "TimeSource.h"

#include <Wire.h>
#include <WiFiS3.h>

#include "Config.h"
#include "Diag.h"
#include "Log.h"
#include "Net.h"
#include "Ntp.h"
#include "Pins.h"

namespace timesource {
namespace {

constexpr unsigned long NTP_RESYNC_INTERVAL_MS = 3600000;  // hourly
constexpr unsigned long NTP_RETRY_INTERVAL_MS = 60000;
constexpr unsigned long NTP_WAIT_MS = 12000;

// 2020-09-13. Anything earlier means the clock was never really set.
constexpr uint32_t MIN_PLAUSIBLE_EPOCH = 1600000000UL;

bool g_ds3231Present = false;
bool g_everSynced = false;
unsigned long g_lastSyncMs = 0;
unsigned long g_lastAttemptMs = 0;

// The clock is kept as an epoch plus the millis() reading it was taken at.
//
// The RA4M1's own RTC is not used: this board fits no 32.768 kHz crystal, so
// that peripheral runs off the low-speed internal oscillator and gained 1-2
// seconds an hour in testing. millis() comes off the 12 MHz crystal and is
// roughly two orders of magnitude better.
bool g_clockSet = false;
uint32_t g_baseEpoch = 0;
unsigned long g_baseMillis = 0;

uint8_t bcdToDec(uint8_t v) { return static_cast<uint8_t>((v / 16 * 10) + (v % 16)); }
uint8_t decToBcd(uint8_t v) { return static_cast<uint8_t>((v / 10 * 16) + (v % 10)); }

// Days since 1970-01-01 for a civil date. Howard Hinnant's days_from_civil.
int32_t daysFromCivil(int32_t y, uint32_t m, uint32_t d) {
  y -= m <= 2;
  const int32_t era = (y >= 0 ? y : y - 399) / 400;
  const uint32_t yoe = static_cast<uint32_t>(y - era * 400);
  const uint32_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const uint32_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + static_cast<int32_t>(doe) - 719468;
}

void civilFromDays(int32_t z, int32_t &y, uint32_t &m, uint32_t &d) {
  z += 719468;
  const int32_t era = (z >= 0 ? z : z - 146096) / 146097;
  const uint32_t doe = static_cast<uint32_t>(z - era * 146097);
  const uint32_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const int32_t yr = static_cast<int32_t>(yoe) + era * 400;
  const uint32_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const uint32_t mp = (5 * doy + 2) / 153;
  d = doy - (153 * mp + 2) / 5 + 1;
  m = mp + (mp < 10 ? 3 : -9);
  y = yr + (m <= 2);
}

bool ds3231Read(uint32_t &epoch) {
  Wire.beginTransmission(RTC_I2C_ADDRESS);
  Wire.write(static_cast<uint8_t>(0));
  if (Wire.endTransmission() != 0) return false;

  if (Wire.requestFrom(static_cast<int>(RTC_I2C_ADDRESS), 7) != 7) return false;

  const uint8_t second = bcdToDec(Wire.read() & 0x7F);
  const uint8_t minute = bcdToDec(Wire.read() & 0x7F);
  const uint8_t hour = bcdToDec(Wire.read() & 0x3F);  // force 24-hour
  Wire.read();                                        // day of week, unused
  const uint8_t day = bcdToDec(Wire.read() & 0x3F);
  const uint8_t month = bcdToDec(Wire.read() & 0x1F);
  const uint16_t year = bcdToDec(Wire.read()) + 2000;

  if (month < 1 || month > 12 || day < 1 || day > 31 || hour > 23) return false;

  const int32_t days = daysFromCivil(year, month, day);
  epoch = static_cast<uint32_t>(days) * 86400UL + hour * 3600UL + minute * 60UL +
          second;
  return true;
}

bool ds3231Write(uint32_t epoch) {
  const int32_t days = static_cast<int32_t>(epoch / 86400UL);
  const uint32_t secsOfDay = epoch % 86400UL;

  int32_t year;
  uint32_t month, day;
  civilFromDays(days, year, month, day);

  Wire.beginTransmission(RTC_I2C_ADDRESS);
  Wire.write(static_cast<uint8_t>(0));
  Wire.write(decToBcd(static_cast<uint8_t>(secsOfDay % 60)));
  Wire.write(decToBcd(static_cast<uint8_t>((secsOfDay / 60) % 60)));
  Wire.write(decToBcd(static_cast<uint8_t>(secsOfDay / 3600)));
  Wire.write(decToBcd(static_cast<uint8_t>(((days % 7) + 11) % 7 + 1)));
  Wire.write(decToBcd(static_cast<uint8_t>(day)));
  Wire.write(decToBcd(static_cast<uint8_t>(month)));
  Wire.write(decToBcd(static_cast<uint8_t>(year - 2000)));
  return Wire.endTransmission() == 0;
}

// Anchors the clock: at millis() == `referenceMs` the true time was
// `epochUtcValue` plus `fractionMs`. Taking the reference explicitly matters
// because an NTP sample can be seconds old by the time it is applied.
void setSystemClock(uint32_t epochUtcValue, uint16_t fractionMs,
                    unsigned long referenceMs) {
  g_baseEpoch = epochUtcValue;
  g_baseMillis = referenceMs - fractionMs;
  g_clockSet = true;
}

}  // namespace

void begin() {
  Wire.begin();

  uint32_t epoch = 0;
  g_ds3231Present = ds3231Read(epoch);

  if (g_ds3231Present && epoch >= MIN_PLAUSIBLE_EPOCH) {
    setSystemClock(epoch, 0, millis());
    LOG("[time] seeded from DS3231");
  } else if (g_ds3231Present) {
    LOG("[time] DS3231 present but unset");
  } else {
    LOG("[time] no DS3231 found");
  }
}

bool syncFromNtp() {
  g_lastAttemptMs = millis();
  if (!net::isConnected()) return false;

  // Preferred path: query an NTP server ourselves, which yields the sub-second
  // fraction and lets us subtract half the round trip.
  const ntp::Timestamp t = ntp::queryBest();
  if (t.valid) {
    setSystemClock(t.seconds, t.milliseconds, t.referenceMs);
    LOG("[time] SNTP sync, epoch %lu.%03u (rtt %u ms)",
        static_cast<unsigned long>(t.seconds), t.milliseconds, t.roundTripMs);
  } else {
    // Fallback: ask the ESP32-S3's own client. Whole seconds only, and it
    // returns 0 for the first few seconds after joining, so poll it.
    uint32_t epoch = 0;
    const unsigned long deadline = millis() + NTP_WAIT_MS;
    while (millis() < deadline) {
      epoch = WiFi.getTime();
      if (epoch >= MIN_PLAUSIBLE_EPOCH) break;
      delay(500);
    }

    if (epoch < MIN_PLAUSIBLE_EPOCH) {
      LOG("[time] NTP unavailable");
      return false;
    }

    // Whole seconds means the truth lies in [epoch, epoch+1); assume the
    // middle so the error is centred rather than always slow.
    setSystemClock(epoch, 500, millis());
    LOG("[time] coarse sync via WiFi.getTime(), epoch %lu",
        static_cast<unsigned long>(epoch));
  }

  const uint32_t epoch = epochUtc();
  g_everSynced = true;
  g_lastSyncMs = millis();
  diag::clockSynced();

  // Certificate validation needs a plausible clock, so TLS is worth another
  // try now that we have one.
  net::allowTlsAgain();

  if (g_ds3231Present) ds3231Write(epoch);
  return true;
}

void poll() {
  if (!net::isConnected()) return;

  const unsigned long interval =
      g_everSynced ? NTP_RESYNC_INTERVAL_MS : NTP_RETRY_INTERVAL_MS;
  if (g_lastAttemptMs != 0 && millis() - g_lastAttemptMs < interval) return;

  syncFromNtp();
}

uint32_t epochUtc() {
  if (!g_clockSet) return 0;
  // Unsigned subtraction stays correct across the ~49-day millis() wrap.
  return g_baseEpoch + (millis() - g_baseMillis) / 1000UL;
}

uint16_t epochMillis() {
  if (!g_clockSet) return 0;
  return static_cast<uint16_t>((millis() - g_baseMillis) % 1000UL);
}

LocalTime now() {
  LocalTime out{};
  const uint32_t utc = epochUtc();
  if (utc == 0) return out;

  const int64_t local = static_cast<int64_t>(utc) + settings.utcOffsetSeconds;
  if (local < 0) return out;

  const uint32_t secsOfDay = static_cast<uint32_t>(local % 86400);
  const uint8_t hour24 = static_cast<uint8_t>(secsOfDay / 3600);

  out.hour12 = hour24 % 12 == 0 ? 12 : hour24 % 12;
  out.minute = static_cast<uint8_t>((secsOfDay / 60) % 60);
  out.second = static_cast<uint8_t>(secsOfDay % 60);
  out.epochLocal = static_cast<uint32_t>(local);
  out.valid = true;
  return out;
}

bool hasDs3231() { return g_ds3231Present; }
bool everSynced() { return g_everSynced; }
unsigned long lastSyncMs() { return g_lastSyncMs; }

}  // namespace timesource
