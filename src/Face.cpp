#include "Face.h"

#include <FspTimer.h>

#include "Display.h"
#include "TimeSource.h"

namespace face {
namespace {

// Fast enough that the Vegas sweep and the dots look smooth, and cheap: the
// handler is integer arithmetic plus a 12-byte SPI burst, about 60 us.
constexpr float TICK_HZ = 60.0f;

FspTimer g_timer;
bool g_running = false;

// Written by the loop with interrupts masked, read by the handler.
volatile uint8_t g_frame[NUM_TUBES];
volatile bool g_upperDot = false;
volatile bool g_lowerDot = false;
volatile bool g_loopOwnsAll = true;

PanelEntry g_panel[MAX_PANEL_ENTRIES];
volatile uint8_t g_panelCount = 0;

#ifdef DEBUG_SERIAL
volatile uint32_t g_lastTickMs = 0;
volatile uint32_t g_worstGapMs = 0;
#endif

void onTick(timer_callback_args_t *) {
#ifdef DEBUG_SERIAL
  const uint32_t now = millis();
  if (g_lastTickMs != 0) {
    const uint32_t gap = now - g_lastTickMs;
    if (gap > g_worstGapMs) g_worstGapMs = gap;
  }
  g_lastTickMs = now;
#endif

  uint8_t glyphs[NUM_TUBES];
  for (uint8_t i = 0; i < NUM_TUBES; i++) glyphs[i] = g_frame[i];

  bool upper = g_upperDot;
  bool lower = g_lowerDot;

  if (!g_loopOwnsAll) {
    // Derive the time here rather than trust the loop's copy, which may be
    // seconds stale if a network call is in progress.
    const timesource::LocalTime t = timesource::now();
    if (t.valid) {
      glyphs[TUBE_HOUR_TENS] = t.hour12 / 10;
      glyphs[TUBE_HOUR_ONES] = t.hour12 % 10;
      glyphs[TUBE_MIN_TENS] = t.minute / 10;
      glyphs[TUBE_MIN_ONES] = t.minute % 10;
      glyphs[TUBE_SEC_TENS] = t.second / 10;
      glyphs[TUBE_SEC_ONES] = t.second % 10;
      upper = lower = (t.second % 2 == 0);

      // Same snapshot, so the screen changes on a second boundary with them.
      if (g_panelCount > 0) {
        const uint8_t slot =
            (t.epochLocal / PANEL_DWELL_SECONDS) % g_panelCount;
        glyphs[TUBE_TEMP_TENS] = g_panel[slot].tens;
        glyphs[TUBE_TEMP_ONES] = g_panel[slot].ones;
        glyphs[TUBE_SYMBOL] = g_panel[slot].symbol;
      } else {
        glyphs[TUBE_TEMP_TENS] = GLYPH_BLANK;
        glyphs[TUBE_TEMP_ONES] = GLYPH_BLANK;
        glyphs[TUBE_SYMBOL] = GLYPH_BLANK;
      }
    }
  }

  display::writeFrame(glyphs, upper, lower);
}

}  // namespace

void begin() {
  if (g_running) return;

  // Ask for a free channel rather than hard-coding one; AGT0 already belongs
  // to millis() and clobbering it would stop the clock outright.
  uint8_t type = GPT_TIMER;
  const int8_t channel = FspTimer::get_available_timer(type);
  if (channel < 0) return;

  if (!g_timer.begin(TIMER_MODE_PERIODIC, type, static_cast<uint8_t>(channel),
                     TICK_HZ, 50.0f, onTick)) {
    return;
  }
  if (!g_timer.setup_overflow_irq()) return;
  if (!g_timer.open()) return;
  if (!g_timer.start()) return;

  g_running = true;
}

void setFrame(const uint8_t glyphs[NUM_TUBES], bool upperDot, bool lowerDot,
              bool loopOwnsAll) {
  noInterrupts();
  for (uint8_t i = 0; i < NUM_TUBES; i++) g_frame[i] = glyphs[i];
  g_upperDot = upperDot;
  g_lowerDot = lowerDot;
  g_loopOwnsAll = loopOwnsAll;
  interrupts();

  // Before the timer is up, keep drawing from the loop so the display works
  // during setup and if the timer could not be claimed.
  if (!g_running) display::writeFrame(glyphs, upperDot, lowerDot);
}

void setPanel(const PanelEntry *entries, uint8_t count) {
  if (count > MAX_PANEL_ENTRIES) count = MAX_PANEL_ENTRIES;
  noInterrupts();
  for (uint8_t i = 0; i < count; i++) g_panel[i] = entries[i];
  g_panelCount = count;
  interrupts();
}

bool isRunning() { return g_running; }

#ifdef DEBUG_SERIAL
uint32_t worstTickGapMs() { return g_worstGapMs; }
void resetWorstTickGap() { g_worstGapMs = 0; g_lastTickMs = 0; }
#endif

}  // namespace face
