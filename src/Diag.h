// Connection log that survives power cycles. The clock is switched off every
// night, so a failure is only diagnosable if its evidence outlives the next
// boot. Shown on the web page; nothing here needs serial.

#pragma once

#include <Arduino.h>

namespace diag {

enum Trigger : uint8_t {
  TRIGGER_BOOT = 1,
  TRIGGER_SETUP_RETRY = 2,  // idle setup mode trying the network again
  TRIGGER_FORM = 3,         // settings saved from the web page
  TRIGGER_BUTTON = 4,       // SET held; no join attempted
};

enum Outcome : uint8_t {
  OUTCOME_JOINED = 1,
  OUTCOME_FAILED = 2,          // every attempt failed; clock went to setup
  OUTCOME_NO_CREDENTIALS = 3,
  OUTCOME_SETUP_BUTTON = 4,
};

constexpr uint8_t MAX_ATTEMPTS = 6;

// Set on an attempt's status when the link came up but DHCP never answered.
constexpr uint8_t STATUS_NO_ADDRESS = 0x40;

// Scan fields when no scan ran, or the scan itself failed.
constexpr uint8_t SCAN_NONE = 0xFF;

struct Join {
  uint8_t attempts = 0;
  uint8_t status[MAX_ATTEMPTS] = {};  // WiFi.status() as each attempt ended
  int8_t rssi = 0;                    // link RSSI on success, scan RSSI on failure
  uint8_t channel = 0;
  uint8_t networksSeen = SCAN_NONE;   // failure only; 0xFF = no scan
  bool ssidSeen = false;              // failure only: our SSID was in the scan
  uint16_t seconds = 0;
};

// Reads and clears the MCU reset flags and counts the boot. Call first.
void begin();

void recordJoin(Trigger trigger, Outcome outcome, const Join &join);
void recordSetupButton();

// Dates this boot's entries once the clock is known good. Before the first
// NTP sync they carry the DS3231's time, which can be badly stale.
void clockSynced();

// Appends the log as HTML definition-list rows, newest first.
void printHtml(Print &out);

// Human-readable cause of the current boot, e.g. "power on".
const char *resetCause();

}  // namespace diag
