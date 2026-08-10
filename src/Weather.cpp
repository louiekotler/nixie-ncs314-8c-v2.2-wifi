#include "Weather.h"

#include <ArduinoJson.h>

#include "Config.h"
#include "Log.h"
#include "Net.h"

namespace weather {
namespace {

constexpr char FORECAST_HOST[] = "api.open-meteo.com";
constexpr char AIR_QUALITY_HOST[] = "air-quality-api.open-meteo.com";
constexpr char GEO_HOST[] = "ip-api.com";

constexpr unsigned long FETCH_INTERVAL_MS = 600000;  // 10 minutes
constexpr unsigned long RETRY_INTERVAL_MS = 60000;

Reading g_temperature{0, false};
Reading g_airQuality{0, false};
Reading g_uvIndex{0, false};
Reading g_wind{0, false};
Reading g_humidity{0, false};

unsigned long g_lastFetchMs = 0;
unsigned long g_lastAttemptMs = 0;

int roundToInt(float v) { return static_cast<int>(lroundf(v)); }

// Reads one number out of the "current" object, leaving the previous value
// alone if the field is missing.
void readCurrent(JsonDocument &doc, const char *field, Reading &out) {
  JsonVariant v = doc["current"][field];
  if (v.isNull()) return;
  out.value = roundToInt(v.as<float>());
  out.valid = true;
}

bool fetchConditions() {
  // timezone=auto makes the response carry a DST-correct utc_offset_seconds
  // for these coordinates, so the clock needs no timezone database.
  char path[256];
  snprintf(path, sizeof(path),
           "/v1/forecast?latitude=%.4f&longitude=%.4f"
           "&current=temperature_2m,uv_index,wind_speed_10m,"
           "relative_humidity_2m"
           "&temperature_unit=fahrenheit&wind_speed_unit=mph&timezone=auto",
           settings.latitude, settings.longitude);

  String body;
  if (!net::httpGet(FORECAST_HOST, path, body)) {
    LOG("[weather] conditions fetch failed");
    return false;
  }

  JsonDocument doc;
  if (deserializeJson(doc, body) != DeserializationError::Ok) {
    LOG("[weather] bad conditions JSON");
    return false;
  }

  readCurrent(doc, "temperature_2m", g_temperature);
  readCurrent(doc, "uv_index", g_uvIndex);
  readCurrent(doc, "wind_speed_10m", g_wind);
  readCurrent(doc, "relative_humidity_2m", g_humidity);

  const int32_t offset = doc["utc_offset_seconds"] | settings.utcOffsetSeconds;
  if (offset != settings.utcOffsetSeconds) {
    settings.utcOffsetSeconds = offset;
    configSave();
    LOG("[weather] utc offset now %ld", static_cast<long>(offset));
  }

  return g_temperature.valid;
}

bool fetchAirQuality() {
  char path[160];
  snprintf(path, sizeof(path),
           "/v1/air-quality?latitude=%.4f&longitude=%.4f&current=us_aqi",
           settings.latitude, settings.longitude);

  String body;
  if (!net::httpGet(AIR_QUALITY_HOST, path, body)) {
    LOG("[weather] air quality fetch failed");
    return false;
  }

  JsonDocument doc;
  if (deserializeJson(doc, body) != DeserializationError::Ok) {
    LOG("[weather] bad air quality JSON");
    return false;
  }

  readCurrent(doc, "us_aqi", g_airQuality);
  return g_airQuality.valid;
}

}  // namespace

bool geolocate() {
  // ip-api.com's free tier is HTTP-only; asking for TLS just wastes a
  // handshake and would mark TLS broken for every other host.
  String body;
  if (!net::httpGet(GEO_HOST, "/json/?fields=status,lat,lon,city", body,
                    /*allowTls=*/false)) {
    LOG("[weather] geolocation request failed");
    return false;
  }

  JsonDocument doc;
  if (deserializeJson(doc, body) != DeserializationError::Ok) return false;
  if (doc["status"] != "success") return false;

  // Rounded to ~1 km. Geolocation is city-level anyway, and this keeps small
  // jitter between boots from rewriting flash.
  settings.latitude = roundf(doc["lat"].as<float>() * 100.0f) / 100.0f;
  settings.longitude = roundf(doc["lon"].as<float>() * 100.0f) / 100.0f;

  LOG("[weather] geolocated to %s %s,%s", doc["city"].as<const char *>(),
      String(settings.latitude, 4).c_str(),
      String(settings.longitude, 4).c_str());
  return true;
}

bool fetchNow() {
  g_lastAttemptMs = millis();
  if (!net::isConnected()) return false;

  const bool conditions = fetchConditions();
  fetchAirQuality();  // independent; a failure here must not lose the rest

  if (conditions) g_lastFetchMs = millis();

  LOG("[weather] %d F, aqi %d, uv %d, wind %d mph, rh %d%%",
      g_temperature.value, g_airQuality.value, g_uvIndex.value,
      g_wind.value, g_humidity.value);
  return conditions;
}

void poll() {
  if (!net::isConnected()) return;

  const unsigned long interval =
      g_temperature.valid ? FETCH_INTERVAL_MS : RETRY_INTERVAL_MS;
  if (g_lastAttemptMs != 0 && millis() - g_lastAttemptMs < interval) return;

  fetchNow();
}

Reading temperatureF() { return g_temperature; }
Reading airQuality() { return g_airQuality; }
Reading uvIndex() { return g_uvIndex; }
Reading windMph() { return g_wind; }
Reading humidity() { return g_humidity; }

unsigned long lastFetchMs() { return g_lastFetchMs; }

}  // namespace weather
