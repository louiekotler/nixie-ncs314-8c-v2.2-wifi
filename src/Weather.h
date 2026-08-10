#pragma once

#include <Arduino.h>

namespace weather {

// Each reading is independent: one endpoint failing must not blank the others.
struct Reading {
  int value;
  bool valid;
};

void poll();

// Fetches conditions and air quality for the configured coordinates.
bool fetchNow();

// Resolves lat/lon from the public IP and stores it in settings.
bool geolocate();

Reading temperatureF();
Reading airQuality();  // US AQI
Reading uvIndex();
Reading humidity();  // relative, percent
Reading windMph();

unsigned long lastFetchMs();

}  // namespace weather
