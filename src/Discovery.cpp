#include "Discovery.h"

#include <ArduinoMDNS.h>
#include <WiFiS3.h>
#include <WiFiUdp.h>

#include "Log.h"
#include "Net.h"

namespace discovery {

const char *HOSTNAME = "nixie";

namespace {

WiFiUDP g_udp;
MDNS g_mdns(g_udp);
bool g_running = false;
bool g_recordAdded = false;

}  // namespace

void begin() {
  if (g_running || !net::isConnected()) return;

  if (!g_mdns.begin(WiFi.localIP(), HOSTNAME)) {
    LOG("[mdns] failed to start");
    return;
  }

  // Advertising the web server as well means the clock also shows up in
  // service browsers, not just to a direct hostname lookup. The library
  // keeps records across restarts, so add it only once.
  if (!g_recordAdded) {
    g_mdns.addServiceRecord("Nixie Clock._http", 80, MDNSServiceTCP);
    g_recordAdded = true;
  }

  g_running = true;
  LOG("[mdns] advertising %s.local", HOSTNAME);
}

void stop() {
  if (!g_running) return;
  // Close the socket without sending goodbye packets: the link they would go
  // out on is already gone, and each send would block on the modem.
  g_udp.stop();
  g_running = false;
  LOG("[mdns] stopped");
}

void poll() {
  if (g_running) g_mdns.run();
}

bool isRunning() { return g_running; }

}  // namespace discovery
