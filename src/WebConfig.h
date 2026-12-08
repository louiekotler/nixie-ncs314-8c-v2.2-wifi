#pragma once

#include <Arduino.h>

namespace webconfig {

// Starts the web server, or restarts it on the current interface. Call after
// every switch between station and access point.
void begin();

// Serves at most one request per call. Poll from loop().
void poll();

// Set when saved settings need a reconnect to take effect.
bool restartRequested();

// Set when the user asked for the hardware self-test.
bool testRequested();

// Set when the user asked to run the Vegas sweep now.
bool vegasRequested();

// millis() at the last request served, or 0 if none has been.
unsigned long lastRequestMs();

}  // namespace webconfig
