#include "WebConfig.h"

#include <WiFiS3.h>

#include "Config.h"
#include "Diag.h"
#include "Discovery.h"
#include "Net.h"
#include "TimeSource.h"
#include "Weather.h"

namespace webconfig {
namespace {

constexpr unsigned long REQUEST_TIMEOUT_MS = 3000;
constexpr int MAX_HEAD_BYTES = 1024;
constexpr int MAX_BODY_BYTES = 1024;

WiFiServer g_server(80);
bool g_restartRequested = false;
bool g_testRequested = false;
bool g_vegasRequested = false;
unsigned long g_lastRequestMs = 0;

// Exact match on the request target, so "/test" can't be hit by "/testing".
bool pathIs(const String &requestLine, const char *path) {
  const int start = requestLine.indexOf(' ');
  if (start < 0) return false;
  const int end = requestLine.indexOf(' ', start + 1);
  if (end < 0) return false;
  return requestLine.substring(start + 1, end) == path;
}

// Reads and discards any request body, so a keep-alive client can't leave
// bytes queued that the next read would mistake for a request line.
void drainBody(WiFiClient &c, const String &head, unsigned long deadline) {
  const int clIndex = head.indexOf("Content-Length:");
  if (clIndex < 0) return;

  int remaining = constrain(head.substring(clIndex + 15).toInt(), 0,
                            MAX_BODY_BYTES);
  while (remaining > 0 && millis() < deadline) {
    if (c.available()) {
      c.read();
      remaining--;
    } else {
      yield();
    }
  }
}

String urlDecode(const String &in) {
  String out;
  out.reserve(in.length());
  for (size_t i = 0; i < in.length(); i++) {
    const char c = in[i];
    if (c == '+') {
      out += ' ';
    } else if (c == '%' && i + 2 < in.length()) {
      out += static_cast<char>(strtol(in.substring(i + 1, i + 3).c_str(), nullptr, 16));
      i += 2;
    } else {
      out += c;
    }
  }
  return out;
}

// Pulls one field out of an application/x-www-form-urlencoded body.
bool formField(const String &body, const char *key, String &value) {
  const String needle = String(key) + "=";
  int start = body.startsWith(needle) ? 0 : body.indexOf("&" + needle);
  if (start < 0) return false;
  if (start > 0) start++;
  start += needle.length();

  int end = body.indexOf('&', start);
  if (end < 0) end = body.length();

  value = urlDecode(body.substring(start, end));
  return true;
}

void copyField(const String &body, const char *key, char *dest, size_t size) {
  String value;
  if (!formField(body, key, value)) return;
  strncpy(dest, value.c_str(), size - 1);
  dest[size - 1] = '\0';
}

// Returns true if the WiFi credentials changed, meaning the link has to be
// rebuilt. Everything else takes effect immediately and needs no reconnect.
bool applyForm(const String &body) {
  String value;

  char previousSsid[SSID_MAX];
  strncpy(previousSsid, settings.ssid, SSID_MAX);
  const bool hadCredentials = configHasCredentials();
  bool passwordChanged = false;

  copyField(body, "ssid", settings.ssid, SSID_MAX);

  // An empty password field means "leave the stored one alone", so a user can
  // change other settings without retyping it.
  if (formField(body, "password", value) && value.length() > 0) {
    passwordChanged = strcmp(settings.password, value.c_str()) != 0;
    strncpy(settings.password, value.c_str(), PASSWORD_MAX - 1);
    settings.password[PASSWORD_MAX - 1] = '\0';
  }

  settings.locationAuto = formField(body, "locauto", value);
  if (formField(body, "lat", value)) settings.latitude = value.toFloat();
  if (formField(body, "lon", value)) settings.longitude = value.toFloat();

  if (formField(body, "backlight", value)) {
    settings.backlightMode = constrain(static_cast<int>(value.toInt()), 0,
                                       BACKLIGHT_MODE_COUNT - 1);
  }
  if (formField(body, "r", value)) settings.backlightR = value.toInt();
  if (formField(body, "g", value)) settings.backlightG = value.toInt();
  if (formField(body, "b", value)) settings.backlightB = value.toInt();

  settings.displayOn = formField(body, "display", value);

  settings.dataScreens = 0;
  if (formField(body, "scrf", value)) settings.dataScreens |= SCREEN_TEMPERATURE;
  if (formField(body, "scra", value)) settings.dataScreens |= SCREEN_AIR_QUALITY;
  if (formField(body, "scrv", value)) settings.dataScreens |= SCREEN_UV_INDEX;
  if (formField(body, "scrs", value)) settings.dataScreens |= SCREEN_WIND;
  if (formField(body, "scrh", value)) settings.dataScreens |= SCREEN_HUMIDITY;

  if (formField(body, "apinterval", value)) {
    settings.antiPoisonIntervalMinutes =
        constrain(static_cast<int>(value.toInt()), 0, 60);
  }
  if (formField(body, "apduration", value)) {
    settings.antiPoisonDurationSeconds =
        constrain(static_cast<uint16_t>(value.toInt()), 2, 60);
  }

  configSave();

  return strcmp(previousSsid, settings.ssid) != 0 || passwordChanged ||
         !hadCredentials;
}

void sendStyle(WiFiClient &c) {
  c.print(F("<style>"
            "*{box-sizing:border-box}"
            "body{background:#12100e;color:#f0e6d2;font:15px/1.5 system-ui,sans-serif;"
            "margin:0;padding:24px;display:flex;justify-content:center}"
            "main{width:100%;max-width:34rem}"
            "h1{font-size:1.3rem;margin:0 0 .25rem;color:#ff9d3c;letter-spacing:.02em}"
            "a{color:#ff9d3c}"
            "p.sub{margin:0 0 1.5rem;color:#8a8175;font-size:.85rem}"
            "fieldset{border:1px solid #34302a;border-radius:8px;margin:0 0 1rem;padding:1rem}"
            "legend{color:#ff9d3c;font-size:.75rem;text-transform:uppercase;"
            "letter-spacing:.08em;padding:0 .4rem}"
            "label{display:block;margin:.6rem 0 .2rem;font-size:.85rem;color:#c4b9a6}"
            "input[type=text],input[type=password],input[type=number],select"
            "{width:100%;background:#1d1a16;border:1px solid #3d382f;border-radius:5px;"
            "color:#f0e6d2;padding:.5rem;font:inherit}"
            "input:focus,select:focus{outline:none;border-color:#ff9d3c}"
            ".row{display:flex;gap:.75rem}.row>div{flex:1}"
            ".check{display:flex;align-items:center;gap:.5rem;margin:.7rem 0}"
            ".check label{margin:0}"
            "button{width:100%;background:#ff9d3c;color:#12100e;border:0;border-radius:6px;"
            "padding:.7rem;font:600 1rem system-ui;cursor:pointer;margin-top:.5rem}"
            "button:hover{background:#ffb367}"
            "button.alt{background:transparent;color:#ff9d3c;"
            "border:1px solid #ff9d3c}"
            "button.alt:hover{background:#2a231b}"
            "dl{display:grid;grid-template-columns:auto 1fr;gap:.35rem 1rem;margin:0;"
            "font-size:.85rem}dt{color:#8a8175}dd{margin:0;font-variant-numeric:tabular-nums}"
            "</style>"));
}

void sendStatus(WiFiClient &c) {
  c.print(F("<fieldset><legend>Status</legend><dl>"));

  c.print(F("<dt>Time</dt><dd>"));
  const timesource::LocalTime t = timesource::now();
  if (t.valid) {
    char buf[16];
    snprintf(buf, sizeof(buf), "%02u:%02u:%02u", t.hour12, t.minute, t.second);
    c.print(buf);
  } else {
    c.print(F("not set"));
  }
  c.print(F("</dd>"));

  c.print(F("<dt>Conditions</dt><dd>"));
  {
    const weather::Reading temp = weather::temperatureF();
    const weather::Reading aqi = weather::airQuality();
    const weather::Reading uv = weather::uvIndex();
    const weather::Reading wind = weather::windMph();
    const weather::Reading rh = weather::humidity();

    if (!temp.valid && !aqi.valid && !uv.valid && !wind.valid && !rh.valid) {
      c.print(F("no reading"));
    } else {
      if (temp.valid) { c.print(temp.value); c.print(F(" &deg;F")); }
      if (aqi.valid)  { c.print(F(" &middot; AQI ")); c.print(aqi.value); }
      if (uv.valid)   { c.print(F(" &middot; UV ")); c.print(uv.value); }
      if (wind.valid) { c.print(F(" &middot; ")); c.print(wind.value);
                        c.print(F(" mph")); }
      if (rh.valid)   { c.print(F(" &middot; ")); c.print(rh.value);
                        c.print(F("% RH")); }
    }
  }
  c.print(F("</dd>"));

  c.print(F("<dt>Network</dt><dd>"));
  if (net::mode() == net::MODE_ACCESS_POINT) {
    c.print(F("setup mode"));
  } else if (net::isConnected()) {
    c.print(settings.ssid);
    c.print(F(" ("));
    c.print(net::rssi());
    c.print(F(" dBm)"));
  } else {
    c.print(F("offline"));
  }
  c.print(F("</dd>"));

  c.print(F("<dt>Address</dt><dd>"));
  c.print(net::ipAddress());
  if (discovery::isRunning()) {
    c.print(F("<br>"));
    c.print(discovery::HOSTNAME);
    c.print(F(".local"));
  }
  c.print(F("</dd>"));

  c.print(F("<dt>NTP</dt><dd>"));
  c.print(timesource::everSynced() ? F("synced") : F("never"));
  c.print(F("</dd>"));

  c.print(F("<dt>RTC backup</dt><dd>"));
  c.print(timesource::hasDs3231() ? F("DS3231 present") : F("none"));
  c.print(F("</dd></dl></fieldset>"));
}

void sendForm(WiFiClient &c) {
  c.print(F("<form method=post action=/save>"));

  c.print(F("<fieldset><legend>WiFi</legend>"
            "<label>Network name</label><input type=text name=ssid value='"));
  c.print(settings.ssid);
  c.print(F("' maxlength=32>"
            "<label>Password</label>"
            "<input type=password name=password placeholder='leave blank to keep current' "
            "maxlength=63></fieldset>"));

  c.print(F("<fieldset><legend>Location</legend><div class=check>"
            "<input type=checkbox name=locauto id=locauto"));
  if (settings.locationAuto) c.print(F(" checked"));
  c.print(F("><label for=locauto>Detect automatically from IP address</label></div>"
            "<div class=row><div><label>Latitude</label>"
            "<input type=text name=lat value='"));
  c.print(String(settings.latitude, 4));
  c.print(F("'></div><div><label>Longitude</label><input type=text name=lon value='"));
  c.print(String(settings.longitude, 4));
  c.print(F("'></div></div></fieldset>"));

  c.print(F("<fieldset><legend>Display</legend><div class=check>"
            "<input type=checkbox name=display id=display"));
  if (settings.displayOn) c.print(F(" checked"));
  c.print(F("><label for=display>Illumination on</label></div>"
            "<p class=sub style='margin:0 0 .5rem'>Tubes, separator dots and "
            "backlight together. The UP button toggles this too.</p>"));

  c.print(F("<label>Data screens</label>"
            "<p class=sub style='margin:0 0 .3rem'>Shown in turn on the right "
            "three tubes, five seconds each. Clear them all to show only the "
            "time.</p>"));
  static const struct {
    const char *field;
    const char *label;
    uint8_t bit;
  } screens[] = {
      {"scrf", "Temperature &middot; F", SCREEN_TEMPERATURE},
      {"scra", "Air quality &middot; A", SCREEN_AIR_QUALITY},
      {"scrv", "UV index &middot; V", SCREEN_UV_INDEX},
      {"scrs", "Wind speed &middot; S", SCREEN_WIND},
      {"scrh", "Humidity &middot; H", SCREEN_HUMIDITY},
  };
  for (const auto &s : screens) {
    c.print(F("<div class=check><input type=checkbox name="));
    c.print(s.field);
    c.print(F(" id="));
    c.print(s.field);
    if (settings.dataScreens & s.bit) c.print(F(" checked"));
    c.print(F("><label for="));
    c.print(s.field);
    c.print(F(">"));
    c.print(s.label);
    c.print(F("</label></div>"));
  }

  c.print(F("<label>Backlight</label><select name=backlight>"));
  static const char *modes[] = {"Off", "Solid colour", "Slow cycle",
                                "Sun position"};
  for (uint8_t i = 0; i < BACKLIGHT_MODE_COUNT; i++) {
    c.print(F("<option value="));
    c.print(i);
    if (settings.backlightMode == i) c.print(F(" selected"));
    c.print(F(">"));
    c.print(modes[i]);
    c.print(F("</option>"));
  }
  c.print(F("</select><div class=row>"));
  const char *names[] = {"r", "g", "b"};
  const char *labels[] = {"Red", "Green", "Blue"};
  const uint8_t values[] = {settings.backlightR, settings.backlightG,
                            settings.backlightB};
  for (uint8_t i = 0; i < 3; i++) {
    c.print(F("<div><label>"));
    c.print(labels[i]);
    c.print(F("</label><input type=number min=0 max=255 name="));
    c.print(names[i]);
    c.print(F(" value="));
    c.print(values[i]);
    c.print(F("></div>"));
  }
  c.print(F("</div></fieldset>"));

  c.print(F("<fieldset><legend>Vegas protocol</legend>"
            "<p class=sub style='margin:0 0 .5rem'>Sweeps every cathode to stop "
            "unused digits going dim. Runs on the clock &mdash; 10 means :00, "
            ":10, :20 and so on. Use a number that divides 60. 0 disables it."
            "</p><div class=row>"
            "<div><label>On minutes divisible by</label>"
            "<input type=number min=0 max=60 name=apinterval value="));
  c.print(settings.antiPoisonIntervalMinutes);
  c.print(F("></div><div><label>For (seconds)</label>"
            "<input type=number min=2 max=60 name=apduration value="));
  c.print(settings.antiPoisonDurationSeconds);
  c.print(F("></div></div></fieldset>"
            "<button type=submit>Save</button></form>"

            "<fieldset style='margin-top:1rem'><legend>Run now</legend>"
            "<form method=post action=/vegas>"
            "<button class=alt type=submit>Vegas protocol</button></form>"
            "<p class=sub>Sweeps every cathode once.</p>"
            "<form method=post action=/test>"
            "<button class=alt type=submit>Hardware self-test</button></form>"
            "<p class=sub style='margin-bottom:0'>Backlight channels, then "
            "every cathode, then each tube alone. About 40 seconds.</p>"
            "</fieldset>"));
}

void sendHead(WiFiClient &c, const char *title) {
  c.println(F("HTTP/1.1 200 OK"));
  c.println(F("Content-Type: text/html; charset=utf-8"));
  c.println(F("Connection: close"));
  c.println();

  c.print(F("<!doctype html><html><head><meta charset=utf-8>"
            "<meta name=viewport content='width=device-width,initial-scale=1'>"
            "<title>"));
  c.print(title);
  c.print(F("</title>"));
  sendStyle(c);
  c.print(F("</head><body><main>"));
}

void sendPage(WiFiClient &c) {
  sendHead(c, "Nixie Clock");
  c.print(F("<h1>Nixie Clock</h1>"
            "<p class=sub>NCS314-8C on Arduino UNO R4 WiFi</p>"));
  sendStatus(c);
  sendForm(c);
  c.print(F("<p class=sub><a href=/log>Diagnostics</a></p>"
            "</main></body></html>"));
}

void sendDiagnostics(WiFiClient &c) {
  sendHead(c, "Diagnostics");
  c.print(F("<h1>Diagnostics</h1><p class=sub><a href=/>Back to settings</a>"
            "</p><fieldset><legend>This start</legend><dl>"
            "<dt>Reset cause</dt><dd>"));
  c.print(diag::resetCause());
  c.print(F("</dd><dt>Uptime</dt><dd>"));
  c.print(millis() / 60000UL);
  c.print(F(" min</dd><dt>WiFi firmware</dt><dd>"));
  c.print(WiFi.firmwareVersion());
  c.print(F("</dd></dl></fieldset>"
            "<fieldset><legend>Connection log</legend><dl>"));
  diag::printHtml(c);
  c.print(F("</dl></fieldset></main></body></html>"));
}

// `refreshSeconds` should cover however long the clock will be too busy to
// serve the page again — long actions block the single-threaded loop.
void sendNotice(WiFiClient &c, const char *title, const char *body,
                uint8_t refreshSeconds) {
  c.println(F("HTTP/1.1 200 OK"));
  c.println(F("Content-Type: text/html; charset=utf-8"));
  c.println(F("Connection: close"));
  c.println();

  c.print(F("<!doctype html><html><head><meta charset=utf-8>"
            "<meta name=viewport content='width=device-width,initial-scale=1'>"
            "<meta http-equiv=refresh content='"));
  c.print(refreshSeconds);
  c.print(F(";url=/'><title>"));
  c.print(title);
  c.print(F("</title>"));
  sendStyle(c);
  c.print(F("</head><body><main><h1>"));
  c.print(title);
  c.print(F("</h1><p class=sub>"));
  c.print(body);
  c.print(F("</p></main></body></html>"));
}

void sendSaved(WiFiClient &c, bool reconnecting) {
  if (reconnecting) {
    sendNotice(c, "Saved",
               "Reconnecting to WiFi. This page returns in about half a "
               "minute &mdash; if the network name changed, rejoin your own "
               "WiFi first. If the clock cannot join, it returns to setup "
               "mode within 5 minutes.", 30);
  } else {
    sendNotice(c, "Saved", "Applied. Refreshing&hellip;", 2);
  }
}

}  // namespace

void begin() {
  // WiFiServer::begin() is a no-op while a socket is open, so after a switch
  // between station and access point the server would keep polling a socket
  // on the old interface. Each poll then waits out the modem's 10 s timeout.
  g_server.end();
  g_server.begin();
}

bool restartRequested() {
  const bool value = g_restartRequested;
  g_restartRequested = false;
  return value;
}

bool testRequested() {
  const bool value = g_testRequested;
  g_testRequested = false;
  return value;
}

bool vegasRequested() {
  const bool value = g_vegasRequested;
  g_vegasRequested = false;
  return value;
}

unsigned long lastRequestMs() { return g_lastRequestMs; }

void poll() {
  WiFiClient client = g_server.available();
  if (!client) return;
  g_lastRequestMs = millis();

  const unsigned long deadline = millis() + REQUEST_TIMEOUT_MS;

  String head;
  head.reserve(512);
  while (client.connected() && millis() < deadline) {
    if (!client.available()) { yield(); continue; }
    head += static_cast<char>(client.read());
    if (head.endsWith("\r\n\r\n")) break;
    if (head.length() > MAX_HEAD_BYTES) break;
  }

  const int firstNewline = head.indexOf('\r');
  const String line = firstNewline > 0 ? head.substring(0, firstNewline) : head;

  // Actions are POST-only. A browser is free to prefetch or re-request a GET
  // link, which would fire the self-test on its own.
  const bool isPost = line.startsWith("POST");

  if (isPost && pathIs(line, "/test")) {
    drainBody(client, head, deadline);
    g_testRequested = true;
    sendNotice(client, "Self-test running",
               "Watch the tubes for about 40 seconds.", 45);
  } else if (isPost && pathIs(line, "/vegas")) {
    drainBody(client, head, deadline);
    g_vegasRequested = true;
    sendNotice(client, "Vegas protocol running",
               "Sweeping every cathode. The time returns shortly.", 15);
  } else if (isPost && pathIs(line, "/save")) {
    int contentLength = 0;
    const int clIndex = head.indexOf("Content-Length:");
    if (clIndex >= 0) contentLength = head.substring(clIndex + 15).toInt();
    contentLength = constrain(contentLength, 0, MAX_BODY_BYTES);

    String body;
    body.reserve(contentLength);
    while (static_cast<int>(body.length()) < contentLength &&
           millis() < deadline) {
      if (client.available()) body += static_cast<char>(client.read());
    }

    // Saving from the setup access point must always try to join, even when
    // nothing changed: leaving that mode is the entire point of the page.
    const bool reconnect =
        applyForm(body) || net::mode() == net::MODE_ACCESS_POINT;
    sendSaved(client, reconnect);
    g_restartRequested = reconnect;
  } else if (pathIs(line, "/log")) {
    sendDiagnostics(client);
  } else {
    sendPage(client);
  }

  client.flush();
  client.stop();
}

}  // namespace webconfig
