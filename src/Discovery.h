// Advertises the clock on the local network as <hostname>.local, so it stays
// reachable when DHCP hands out a different address.

#pragma once

#include <Arduino.h>

namespace discovery {

extern const char *HOSTNAME;  // without the .local suffix

// Starts advertising. Call once the station link has an address.
void begin();

// Answers mDNS queries. Cheap; call from loop().
void poll();

bool isRunning();

}  // namespace discovery
