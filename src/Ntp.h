// Minimal SNTP client (RFC 4330) over UDP.
//
// WiFi.getTime() only returns whole seconds, which leaves the clock up to a
// second out. NTP packets carry a 32-bit fraction field, and querying the
// server directly also lets us subtract half the round trip.

#pragma once

#include <Arduino.h>

namespace ntp {

struct Timestamp {
  uint32_t seconds;      // Unix epoch, UTC
  uint16_t milliseconds; // 0-999 into that second
  uint16_t roundTripMs;  // request-to-response, for diagnostics

  // millis() when this reading was true. A sample kept by queryBest() can be
  // seconds old by the time it is applied, so the caller must anchor to this
  // rather than to millis() at apply time.
  unsigned long referenceMs;

  bool valid;
};

// Queries an NTP server once. Blocks for up to `timeoutMs`.
Timestamp query(const char *host = "pool.ntp.org",
                unsigned long timeoutMs = 2000);

// Queries several times and keeps the reply with the shortest round trip.
// Half the round trip is the correction we apply, so it is also the error
// bound — the fastest exchange is the most trustworthy. Standard NTP practice.
Timestamp queryBest(const char *host = "pool.ntp.org", uint8_t samples = 4);

}  // namespace ntp
