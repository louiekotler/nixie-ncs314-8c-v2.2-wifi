#include "Net.h"

#include <WiFiS3.h>

#include "Config.h"
#include "Log.h"

namespace net {

const char *AP_SSID = "NixieClock-Setup";

namespace {

constexpr unsigned long CONNECT_TIMEOUT_MS = 25000;
constexpr uint8_t CONNECT_ATTEMPTS = 6;
constexpr unsigned long CONNECT_RETRY_DELAY_MS = 10000;
constexpr unsigned long HTTP_TIMEOUT_MS = 8000;
constexpr unsigned long RECONNECT_INTERVAL_MS = 30000;
constexpr size_t MAX_BODY_BYTES = 2048;

Mode g_mode = MODE_OFFLINE;
unsigned long g_lastReconnectMs = 0;

// Cleared when TLS fails so we stop paying for a doomed handshake on every
// request. Restored once the clock is set, since an unset clock is the usual
// reason certificate validation fails.
bool g_preferTls = true;

bool hasAddress() {
  return static_cast<uint32_t>(WiFi.localIP()) != 0;
}

// Issues an HTTP/1.0 request. 1.0 is deliberate: a server must not use chunked
// transfer encoding when replying to it, which saves us de-chunking here.
bool fetch(Client &client, const char *host, uint16_t port, const char *path,
           String &body) {
  if (!client.connect(host, port)) return false;

  client.print(F("GET "));
  client.print(path);
  client.println(F(" HTTP/1.0"));
  client.print(F("Host: "));
  client.println(host);
  client.println(F("User-Agent: NixieClock/1.0"));
  client.println(F("Connection: close"));
  client.println();

  const unsigned long deadline = millis() + HTTP_TIMEOUT_MS;

  String statusLine;
  while (client.connected() || client.available()) {
    if (millis() > deadline) { client.stop(); return false; }
    if (!client.available()) { yield(); continue; }
    const char c = client.read();
    if (c == '\n') break;
    if (c != '\r') statusLine += c;
  }
  if (statusLine.indexOf(F("200")) < 0) { client.stop(); return false; }

  // Skip headers: the blank line separating them from the body.
  int newlineRun = 0;
  while (client.connected() || client.available()) {
    if (millis() > deadline) { client.stop(); return false; }
    if (!client.available()) { yield(); continue; }
    const char c = client.read();
    if (c == '\n') {
      if (++newlineRun == 2) break;
    } else if (c != '\r') {
      newlineRun = 0;
    }
  }

  body = "";
  while (client.connected() || client.available()) {
    if (millis() > deadline) break;
    if (!client.available()) { yield(); continue; }
    if (body.length() >= MAX_BODY_BYTES) break;
    body += static_cast<char>(client.read());
  }

  client.stop();
  return body.length() > 0;
}

}  // namespace

void begin() {
  if (WiFi.status() == WL_NO_MODULE) {
    LOG("[net] WiFi module not responding");
  }
}

bool connectStation() {
  if (!configHasCredentials()) return false;

  if (g_mode == MODE_ACCESS_POINT) LOG("[net] leaving setup AP");

  for (uint8_t attempt = 1; attempt <= CONNECT_ATTEMPTS; attempt++) {
    LOG("[net] connecting to %s (attempt %u/%u)", settings.ssid, attempt,
        CONNECT_ATTEMPTS);
    WiFi.begin(settings.ssid, settings.password);

    const unsigned long deadline = millis() + CONNECT_TIMEOUT_MS;
    while (WiFi.status() != WL_CONNECTED && millis() < deadline) {
      delay(250);
    }

    if (WiFi.status() == WL_CONNECTED) break;

    LOG("[net] attempt %u failed", attempt);
    if (attempt < CONNECT_ATTEMPTS) delay(CONNECT_RETRY_DELAY_MS);
  }

  if (WiFi.status() != WL_CONNECTED) {
    LOG("[net] connect failed after %u attempts", CONNECT_ATTEMPTS);
    g_mode = MODE_OFFLINE;
    return false;
  }

  const unsigned long deadline = millis() + CONNECT_TIMEOUT_MS;

  // WL_CONNECTED means associated, which happens before DHCP hands out a
  // lease. Without this wait the first requests go out with no address.
  while (!hasAddress() && millis() < deadline) {
    delay(100);
  }

  if (!hasAddress()) {
    LOG("[net] associated but no DHCP lease");
    g_mode = MODE_OFFLINE;
    return false;
  }

  g_mode = MODE_STATION;
  LOG("[net] connected, ip %s", ipAddress().c_str());
  return true;
}

void startAccessPoint() {
  LOG("[net] starting setup AP: %s", AP_SSID);

  if (WiFi.beginAP(AP_SSID) != WL_AP_LISTENING) {
    LOG("[net] failed to start AP");
    g_mode = MODE_OFFLINE;
    return;
  }

  g_mode = MODE_ACCESS_POINT;
  LOG("[net] setup page at http://%s", ipAddress().c_str());
}

void poll() {
  if (g_mode != MODE_STATION) return;
  if (WiFi.status() == WL_CONNECTED) return;

  if (millis() - g_lastReconnectMs < RECONNECT_INTERVAL_MS) return;
  g_lastReconnectMs = millis();

  LOG("[net] link lost, reconnecting");
  WiFi.begin(settings.ssid, settings.password);
}

Mode mode() { return g_mode; }

bool isConnected() {
  return g_mode == MODE_STATION && WiFi.status() == WL_CONNECTED && hasAddress();
}

void allowTlsAgain() { g_preferTls = true; }

bool usingTls() { return g_preferTls; }

String ipAddress() {
  const IPAddress ip = WiFi.localIP();
  char buf[16];
  snprintf(buf, sizeof(buf), "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
  return String(buf);
}

int32_t rssi() { return WiFi.RSSI(); }

bool httpGet(const char *host, const char *path, String &body, bool allowTls) {
  if (!isConnected()) return false;

  if (allowTls && g_preferTls) {
    WiFiSSLClient tls;
    if (fetch(tls, host, 443, path, body)) return true;
    g_preferTls = false;
    LOG("[net] TLS failed, falling back to http");
  }

  WiFiClient plain;
  return fetch(plain, host, 80, path, body);
}

}  // namespace net
