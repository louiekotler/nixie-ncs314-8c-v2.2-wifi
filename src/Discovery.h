// Advertises the clock on the local network as <hostname>.local, so it stays
// reachable when DHCP hands out a different address.

#pragma once

#include <Arduino.h>

namespace discovery {

extern const char *HOSTNAME;  // without the .local suffix

// Starts advertising. Call once the station link has an address.
void begin();

// Stops advertising. Call before leaving station mode: polling a socket bound
// to a link that no longer exists times out in the modem on every pass, which
// slows the loop to one pass every ten seconds.
void stop();

// Answers mDNS queries. Cheap; call from loop().
void poll();

bool isRunning();

}  // namespace discovery
