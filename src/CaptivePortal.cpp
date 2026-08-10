#include "CaptivePortal.h"

#include <WiFiS3.h>
#include <WiFiUdp.h>

#include "Log.h"

namespace captive {
namespace {

constexpr uint16_t DNS_PORT = 53;
constexpr size_t MAX_PACKET = 512;  // classic DNS-over-UDP limit
constexpr size_t HEADER_LEN = 12;

constexpr uint16_t TYPE_A = 1;
constexpr uint32_t ANSWER_TTL = 60;

WiFiUDP g_udp;
bool g_running = false;

uint16_t be16(const uint8_t *p) {
  return static_cast<uint16_t>(p[0]) << 8 | p[1];
}

void put16(uint8_t *p, uint16_t v) {
  p[0] = static_cast<uint8_t>(v >> 8);
  p[1] = static_cast<uint8_t>(v);
}

// Length of the encoded question name, including its terminating zero.
// Returns 0 if the name runs past the end of the packet.
size_t nameLength(const uint8_t *packet, size_t len) {
  size_t i = HEADER_LEN;
  while (i < len) {
    const uint8_t label = packet[i];
    if (label == 0) return i - HEADER_LEN + 1;
    if (label & 0xC0) return 0;  // compression pointer; not valid in a query
    i += label + 1;
  }
  return 0;
}

}  // namespace

void begin() {
  if (g_running) return;
  if (!g_udp.begin(DNS_PORT)) {
    LOG("[captive] could not bind DNS port");
    return;
  }
  g_running = true;
  LOG("[captive] DNS redirect active");
}

void stop() {
  if (!g_running) return;
  g_udp.stop();
  g_running = false;
}

void poll() {
  if (!g_running) return;

  const int size = g_udp.parsePacket();
  if (size < static_cast<int>(HEADER_LEN) ||
      size > static_cast<int>(MAX_PACKET)) {
    return;
  }

  uint8_t packet[MAX_PACKET];
  const int read = g_udp.read(packet, sizeof(packet));
  if (read < static_cast<int>(HEADER_LEN)) return;
  const size_t len = static_cast<size_t>(read);

  // Only answer standard queries carrying exactly one question.
  const bool isQuery = (packet[2] & 0x80) == 0;
  const uint8_t opcode = (packet[2] >> 3) & 0x0F;
  if (!isQuery || opcode != 0 || be16(packet + 4) != 1) return;

  const size_t nameLen = nameLength(packet, len);
  if (nameLen == 0 || HEADER_LEN + nameLen + 4 > len) return;

  const uint16_t qtype = be16(packet + HEADER_LEN + nameLen);
  const size_t questionEnd = HEADER_LEN + nameLen + 4;

  uint8_t reply[MAX_PACKET];
  memcpy(reply, packet, questionEnd);

  reply[2] = 0x84;  // response, authoritative
  reply[3] = 0x00;  // no error
  put16(reply + 6, 0);   // answers, filled in below
  put16(reply + 8, 0);   // authority
  put16(reply + 10, 0);  // additional

  size_t length = questionEnd;

  // Answer A queries with our own address and nothing else. Returning an A
  // record for an AAAA query would be malformed, and an empty NOERROR makes
  // the client fall back to IPv4, which is what we want.
  if (qtype == TYPE_A) {
    const IPAddress ip = WiFi.localIP();
    uint8_t *a = reply + length;
    put16(a, 0xC00C);  // pointer back to the question name
    put16(a + 2, TYPE_A);
    put16(a + 4, 1);  // class IN
    a[6] = static_cast<uint8_t>(ANSWER_TTL >> 24);
    a[7] = static_cast<uint8_t>(ANSWER_TTL >> 16);
    a[8] = static_cast<uint8_t>(ANSWER_TTL >> 8);
    a[9] = static_cast<uint8_t>(ANSWER_TTL);
    put16(a + 10, 4);  // address length
    a[12] = ip[0];
    a[13] = ip[1];
    a[14] = ip[2];
    a[15] = ip[3];

    length += 16;
    put16(reply + 6, 1);
  }

  g_udp.beginPacket(g_udp.remoteIP(), g_udp.remotePort());
  g_udp.write(reply, length);
  g_udp.endPacket();
}

bool isRunning() { return g_running; }

}  // namespace captive
