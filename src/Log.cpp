#include "Log.h"

#ifdef DEBUG_SERIAL

#include <stdarg.h>

void logBegin() {
  Serial.begin(115200);
  const unsigned long deadline = millis() + 2000;
  while (!Serial && millis() < deadline) {}
}

void logf(const char *fmt, ...) {
  char buf[160];
  va_list args;
  va_start(args, fmt);
  vsnprintf(buf, sizeof(buf), fmt, args);
  va_end(args);
  Serial.println(buf);
}

#endif
