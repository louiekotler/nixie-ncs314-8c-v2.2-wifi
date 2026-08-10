#include "SolarColor.h"

#include <SolarPosition_Fork.h>

namespace solarcolor {
namespace {

// calculateSolarPosition() takes and returns radians.
SolarPosition_t positionAt(uint32_t epochUtc, float latitude, float longitude) {
  return calculateSolarPosition(static_cast<time_t>(epochUtc),
                                latitude * DEG_TO_RAD,
                                longitude * DEG_TO_RAD);
}

uint8_t clamp255(float v) {
  if (v <= 0.0f) return 0;
  if (v >= 255.0f) return 255;
  return static_cast<uint8_t>(v + 0.5f);
}

}  // namespace

float elevationDeg(uint32_t epochUtc, float latitude, float longitude) {
  return positionAt(epochUtc, latitude, longitude).elevation * RAD_TO_DEG;
}

Rgb colorFor(uint32_t epochUtc, float latitude, float longitude) {
  const SolarPosition_t pos = positionAt(epochUtc, latitude, longitude);

  const float elevation = pos.elevation;
  const float extreme = elevation >= 0.0f ? pos.solar_noon : pos.solar_midnight;

  // Inside the polar circles the sun can miss its own computed extreme, and at
  // the equinox solar_midnight approaches zero. Guard the division.
  if (extreme == 0.0f) return Rgb{255, 0, 0};

  // 0% at the horizon, 100% at the day's extreme. Units cancel, so radians
  // are fine here.
  float progress = (elevation / extreme) * 100.0f;
  if (progress < 0.0f) progress = 0.0f;
  if (progress > 100.0f) progress = 100.0f;

  Rgb col{0, 0, 0};

  if (elevation >= 0.0f) {
    if (progress < 20.0f) {  // red -> orange
      const float k = progress / 20.0f;
      col.r = 255;
      col.g = clamp255(k * 165.0f);
    } else {  // orange -> yellow
      const float k = (progress - 20.0f) / 80.0f;
      col.r = 255;
      col.g = clamp255(165.0f + k * 35.0f);
    }
  } else {
    if (progress < 20.0f) {  // red -> purple
      const float k = progress / 20.0f;
      col.r = clamp255(255.0f - k * 127.0f);
      col.b = clamp255(k * 255.0f);
    } else {  // purple -> blue
      const float k = (progress - 20.0f) / 80.0f;
      col.r = clamp255(128.0f - k * 128.0f);
      col.b = 255;
    }
  }

  return col;
}

}  // namespace solarcolor
