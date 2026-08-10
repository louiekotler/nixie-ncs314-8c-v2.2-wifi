// Serial logging, compiled out unless DEBUG_SERIAL is defined. In normal use
// the clock runs headless, so the web page is the real status interface.
// Build the debug variant with:  pio run -e debug -t upload
//
// Never put anything with a side effect in a LOG() argument. The call
// disappears entirely in a release build and takes the side effect with it,
// which is silent and will not show up in any debug testing.

#pragma once

#include <Arduino.h>

#ifdef DEBUG_SERIAL

void logBegin();
void logf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

#define LOG_BEGIN() logBegin()
#define LOG(...) logf(__VA_ARGS__)
#define IF_DEBUG(x) x

#else

// Still compiles the call so format strings and argument types are checked,
// but behind `if (false)` so the optimiser removes it and nothing runs.
inline void logf(const char *, ...) __attribute__((format(printf, 1, 2)));
inline void logf(const char *, ...) {}

#define LOG_BEGIN() ((void)0)
#define LOG(...) do { if (false) logf(__VA_ARGS__); } while (false)
#define IF_DEBUG(x)

#endif
