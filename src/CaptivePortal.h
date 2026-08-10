// Makes the setup access point behave like a public-WiFi login page, so a
// phone opens the settings form on its own instead of the user having to
// remember an IP address.
//
// Phones test for a captive portal by fetching a known URL over HTTP right
// after joining — Apple uses captive.apple.com, Android and Windows their own.
// Answering every DNS query with our own address sends that probe to our web
// server, and the unexpected reply is what triggers the sign-in sheet.

#pragma once

#include <Arduino.h>

namespace captive {

// Starts answering DNS for every name with the access point's address.
void begin();

// Serves any pending query. Cheap; call from loop().
void poll();

void stop();
bool isRunning();

}  // namespace captive
