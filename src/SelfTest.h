#pragma once

// Blocking hardware walk-through, about 40 seconds. Lights each backlight
// channel on its own, then every cathode of every tube, then each tube alone —
// enough to tell a dead tube from a dead cathode from a wiring mistake.
//
// Triggered from the web page (/test) or, in debug builds, by sending 't'.

namespace selftest {

void run();

// True while run() is driving the tubes; yield() must not redraw over it.
bool isRunning();

}  // namespace selftest
