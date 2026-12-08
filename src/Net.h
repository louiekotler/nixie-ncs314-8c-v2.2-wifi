#pragma once

#include <Arduino.h>

#include "Diag.h"

namespace net {

enum Mode : uint8_t {
  MODE_OFFLINE,
  MODE_STATION,
  MODE_ACCESS_POINT,
};

// SSID the clock advertises when it has no usable credentials.
extern const char *AP_SSID;

void begin();

// Tries the stored credentials up to `attempts` times, recording each
// attempt in `join`. Returns true on success, false if every attempt failed
// or none are stored.
bool connectStation(uint8_t attempts, diag::Join &join);

// Brings up the setup access point at 192.168.4.1.
void startAccessPoint();

// Reconnects if a station link has dropped. Cheap to call from loop().
void poll();

Mode mode();
bool isConnected();
String ipAddress();
int32_t rssi();

// Fetches a URL body, falling back to plain HTTP if TLS fails — WiFiS3's TLS
// stack is picky about some hosts. Pass allowTls=false for hosts that only
// serve HTTP, so one such host doesn't poison TLS for the others.
bool httpGet(const char *host, const char *path, String &body,
             bool allowTls = true);

// Re-enables TLS after it was disabled by a failure. Call once the clock is
// set — certificate validation needs a plausible time to work at all.
void allowTlsAgain();

// False once a TLS handshake has failed and requests fell back to plain HTTP.
bool usingTls();

}  // namespace net
