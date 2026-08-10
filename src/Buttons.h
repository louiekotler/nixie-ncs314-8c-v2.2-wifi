#pragma once

#include <Arduino.h>

namespace buttons {

enum Event : uint8_t {
  EVENT_NONE,
  EVENT_SET_LONG,
  EVENT_UP_SHORT,
  EVENT_DOWN_SHORT,
};

void begin();

// Returns one event per call, or EVENT_NONE. Poll from loop().
Event poll();

}  // namespace buttons
