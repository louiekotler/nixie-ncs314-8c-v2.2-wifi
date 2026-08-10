#include "Ntp.h"

#include <WiFiS3.h>
#include <WiFiUdp.h>

#include "Log.h"

namespace ntp {
namespace {

constexpr uint16_t NTP_PORT = 123;
constexpr uint16_t LOCAL_PORT = 2390;
constexpr size_t PACKET_SIZE = 48;

// NTP counts from 1900-01-01, Unix from 1970-01-01.
constexpr uint32_t NTP_TO_UNIX_EPOCH = 2208988800UL;

constexpr uint32_t MIN_PLAUSIBLE_EPOCH = 1600000000UL;

uint32_t beU32(const uint8_t *p) {
  return (static_cast<uint32_t>(p[0]) << 24) |
         (static_cast<uint32_t>(p[1]) << 16) |
         (static_cast<uint32_t>(p[2]) << 8) | p[3];
}

}  // namespace

Timestamp query(const char *host, unsigned long timeoutMs) {
  Timestamp out{};

  WiFiUDP udp;
  if (!udp.begin(LOCAL_PORT)) return out;

  uint8_t packet[PACKET_SIZE] = {0};
  // LI = 0 (no warning), Version = 4, Mode = 3 (client).
  packet[0] = 0b00100011;

  const unsigned long sentAt = millis();
  if (!udp.beginPacket(host, NTP_PORT) ||
      udp.write(packet, PACKET_SIZE) != PACKET_SIZE || !udp.endPacket()) {
    udp.stop();
    return out;
  }

  int size = 0;
  while (millis() - sentAt < timeoutMs) {
    size = udp.parsePacket();
    if (size >= static_cast<int>(PACKET_SIZE)) break;
    delay(5);
  }

  if (size < static_cast<int>(PACKET_SIZE)) {
    udp.stop();
    return out;
  }

  const unsigned long receivedAt = millis();
  udp.read(packet, PACKET_SIZE);
  udp.stop();

  // Transmit timestamp: seconds at bytes 40-43, fraction at 44-47.
  const uint32_t ntpSeconds = beU32(packet + 40);
  const uint32_t ntpFraction = beU32(packet + 44);
  if (ntpSeconds < NTP_TO_UNIX_EPOCH) return out;

  uint32_t unixSeconds = ntpSeconds - NTP_TO_UNIX_EPOCH;
  if (unixSeconds < MIN_PLAUSIBLE_EPOCH) return out;

  // Fraction is a binary fraction of a second; scale without overflowing.
  uint32_t ms = static_cast<uint32_t>((static_cast<uint64_t>(ntpFraction) *
                                       1000ULL) >> 32);

  // The server stamped the packet before sending, so the reading is stale by
  // roughly half the round trip.
  const unsigned long roundTrip = receivedAt - sentAt;
  ms += static_cast<uint32_t>(roundTrip / 2);
  while (ms >= 1000) {
    ms -= 1000;
    unixSeconds++;
  }

  out.seconds = unixSeconds;
  out.milliseconds = static_cast<uint16_t>(ms);
  out.roundTripMs = static_cast<uint16_t>(min(roundTrip, 65535UL));
  out.referenceMs = receivedAt;
  out.valid = true;
  return out;
}

Timestamp queryBest(const char *host, uint8_t samples) {
  Timestamp best{};

  for (uint8_t i = 0; i < samples; i++) {
    const Timestamp t = query(host);
    if (!t.valid) continue;
    if (!best.valid || t.roundTripMs < best.roundTripMs) best = t;

    // Good enough that further sampling cannot meaningfully improve it.
    if (best.roundTripMs <= 40) break;
    delay(120);
  }

  return best;
}

}  // namespace ntp
