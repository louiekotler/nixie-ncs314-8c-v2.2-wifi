#pragma once

#include <Arduino.h>

namespace timesource {

struct LocalTime {
  uint8_t hour12;  // 1-12
  uint8_t minute;
  uint8_t second;
  uint32_t epochLocal;  // local seconds; anything cycling on a boundary
                        // should derive from this so it moves with the digits
  bool valid;
};

void begin();

// Reads NTP (served by the onboard ESP32-S3) and writes the result to both the
// RA4M1 RTC and the shield's DS3231. Returns true on success.
bool syncFromNtp();

// Re-syncs on the usual cadence when the network is up. Cheap to call often.
void poll();

LocalTime now();

// Seconds since epoch, UTC. Zero if the clock was never set.
uint32_t epochUtc();

// Milliseconds elapsed into the current second, 0-999.
uint16_t epochMillis();

bool hasDs3231();
bool everSynced();
unsigned long lastSyncMs();

}  // namespace timesource
