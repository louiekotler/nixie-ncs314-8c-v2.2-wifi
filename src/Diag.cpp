#include "Diag.h"

#include <DataFlashBlockDevice.h>
#include <TimeLib.h>

#include "Config.h"
#include "Log.h"
#include "TimeSource.h"

namespace diag {
namespace {

// The second 1 KB erase block of data flash. Settings live in the first, so a
// write torn by the nightly power-off can never take the credentials with it.
// Written directly rather than through EEPROM, which erases and reprograms the
// whole block once per changed byte.
constexpr uint32_t LOG_ADDR = 1024;
constexpr uint32_t LOG_BLOCK_SIZE = 1024;

constexpr uint32_t LOG_MAGIC = 0x4E44474C;  // "NDGL"
constexpr uint16_t LOG_VERSION = 1;
constexpr uint8_t LOG_ENTRIES = 24;

constexpr uint8_t FLAG_SSID_SEEN = 1 << 0;
constexpr uint8_t FLAG_DATED = 1 << 1;  // epoch came from NTP, not the DS3231

struct Entry {
  uint32_t epoch;  // UTC at the event, 0 if unknown
  uint32_t uptimeSeconds;
  uint16_t boot;
  uint8_t trigger;
  uint8_t outcome;
  uint8_t rstsr0;
  uint8_t rstsr2;
  uint16_t rstsr1;
  uint8_t attempts;
  uint8_t status[MAX_ATTEMPTS];
  int8_t rssi;
  uint8_t channel;
  uint8_t networksSeen;
  uint8_t flags;
  uint16_t seconds;
  uint16_t repeats;  // further identical failures folded into this entry
};

struct StoredLog {
  uint32_t magic;
  uint16_t version;
  uint16_t crc;  // over everything after this field
  uint16_t boots;
  uint8_t next;
  uint8_t count;
  Entry entries[LOG_ENTRIES];
};

static_assert(sizeof(StoredLog) <= LOG_BLOCK_SIZE, "log must fit one block");

StoredLog g_log;
uint16_t g_boot = 0;
uint8_t g_rstsr0 = 0;
uint16_t g_rstsr1 = 0;
uint8_t g_rstsr2 = 0;

uint16_t crc16(const uint8_t *data, size_t len) {
  uint16_t crc = 0xFFFF;
  for (size_t i = 0; i < len; i++) {
    crc ^= static_cast<uint16_t>(data[i]) << 8;
    for (uint8_t bit = 0; bit < 8; bit++) {
      crc = (crc & 0x8000) ? static_cast<uint16_t>((crc << 1) ^ 0x1021)
                           : static_cast<uint16_t>(crc << 1);
    }
  }
  return crc;
}

uint16_t logCrc(const StoredLog &l) {
  const uint8_t *start = reinterpret_cast<const uint8_t *>(&l.boots);
  const uint8_t *end = reinterpret_cast<const uint8_t *>(&l) + sizeof(l);
  return crc16(start, static_cast<size_t>(end - start));
}

void save() {
  g_log.magic = LOG_MAGIC;
  g_log.version = LOG_VERSION;
  g_log.boots = g_boot;
  g_log.crc = logCrc(g_log);

  DataFlashBlockDevice &flash = DataFlashBlockDevice::getInstance();
  if (flash.erase(LOG_ADDR, LOG_BLOCK_SIZE) != 0) {
    LOG("[diag] erase failed");
    return;
  }
  if (flash.program(&g_log, LOG_ADDR, sizeof(g_log)) != 0) {
    LOG("[diag] write failed");
  }
}

Entry &append(Trigger trigger, Outcome outcome) {
  Entry &e = g_log.entries[g_log.next];
  memset(&e, 0, sizeof(e));
  g_log.next = (g_log.next + 1) % LOG_ENTRIES;
  if (g_log.count < LOG_ENTRIES) g_log.count++;

  e.boot = g_boot;
  e.trigger = trigger;
  e.outcome = outcome;
  e.rstsr0 = g_rstsr0;
  e.rstsr1 = g_rstsr1;
  e.rstsr2 = g_rstsr2;
  e.uptimeSeconds = millis() / 1000;
  e.epoch = timesource::epochUtc();
  if (timesource::everSynced()) e.flags |= FLAG_DATED;
  return e;
}

const char *statusName(uint8_t s) {
  if (s & STATUS_NO_ADDRESS) return "no DHCP address";
  switch (s) {
    case 0: return "idle";
    case 1: return "network not found";
    case 3: return "connected";
    case 4: return "connect failed";
    case 5: return "connection lost";
    case 6: return "disconnected";
    case 255: return "no WiFi module";
    default: return "unknown status";
  }
}

// The bootloader clears RSTSR0 before the sketch runs, taking the power-on and
// low-voltage flags with it. A cold start still shows as CWSF 0, since only
// power-on clears it, but a supply dip and the reset pin look identical.
const char *causeFor(uint8_t r0, uint16_t r1, uint8_t r2) {
  if ((r0 & 0x01) || !(r2 & 0x01)) return "power on";
  if (r1 & 0x03) return "watchdog";
  if (r1 & 0x04) return "software reset";
  if (r1) return "CPU fault";
  return "reset pin or low voltage";
}

const char *triggerName(uint8_t t) {
  switch (t) {
    case TRIGGER_BOOT: return "Startup";
    case TRIGGER_SETUP_RETRY: return "Retry from setup";
    case TRIGGER_FORM: return "Settings saved";
    case TRIGGER_BUTTON: return "SET held";
    default: return "Event";
  }
}

void printWhen(Print &out, const Entry &e) {
  if (!(e.flags & FLAG_DATED) || e.epoch == 0) {
    out.print(F("Boot "));
    out.print(e.boot);
    return;
  }
  tmElements_t tm;
  breakTime(static_cast<time_t>(e.epoch + settings.utcOffsetSeconds), tm);
  static const char *const MONTHS[] = {"Jan", "Feb", "Mar", "Apr",
                                       "May", "Jun", "Jul", "Aug",
                                       "Sep", "Oct", "Nov", "Dec"};
  const uint8_t hour12 = tm.Hour % 12 == 0 ? 12 : tm.Hour % 12;
  char buf[24];
  snprintf(buf, sizeof(buf), "%s %u, %u:%02u %s", MONTHS[(tm.Month + 11) % 12],
           tm.Day, hour12, tm.Minute, tm.Hour < 12 ? "AM" : "PM");
  out.print(buf);
}

// Run-length prints per-attempt statuses: "network not found ×5, connected".
void printAttempts(Print &out, const Entry &e) {
  const uint8_t n = min(e.attempts, MAX_ATTEMPTS);
  for (uint8_t i = 0; i < n;) {
    uint8_t run = 1;
    while (i + run < n && e.status[i + run] == e.status[i]) run++;
    if (i > 0) out.print(F(", "));
    out.print(statusName(e.status[i]));
    if (run > 1) {
      out.print(F(" &times;"));
      out.print(run);
    }
    i += run;
  }
}

void printEntry(Print &out, const Entry &e) {
  out.print(F("<dt>"));
  printWhen(out, e);
  out.print(F("</dt><dd>"));
  out.print(triggerName(e.trigger));
  if (e.trigger == TRIGGER_BOOT) {
    out.print(F(" ("));
    out.print(causeFor(e.rstsr0, e.rstsr1, e.rstsr2));
    out.print(F(")"));
  }
  out.print(F(": "));

  switch (e.outcome) {
    case OUTCOME_JOINED:
      out.print(F("joined in "));
      out.print(e.seconds);
      out.print(F(" s at "));
      out.print(e.rssi);
      out.print(F(" dBm"));
      if (e.attempts > 1) {
        out.print(F(" after "));
        printAttempts(out, e);
      }
      break;

    case OUTCOME_FAILED:
      out.print(F("<b>no connection</b> after "));
      out.print(e.seconds);
      out.print(F(" s ("));
      printAttempts(out, e);
      out.print(F("). "));
      if (e.networksSeen == SCAN_NONE) {
        out.print(F("Scan failed."));
      } else if (e.flags & FLAG_SSID_SEEN) {
        out.print(F("Network visible at "));
        out.print(e.rssi);
        out.print(F(" dBm, channel "));
        out.print(e.channel);
        out.print(F("."));
      } else {
        out.print(F("Network not visible; "));
        out.print(e.networksSeen);
        out.print(F(" others seen."));
      }
      if (e.repeats > 0) {
        out.print(F(" Failed "));
        out.print(e.repeats);
        out.print(F(" more times."));
      }
      break;

    case OUTCOME_NO_CREDENTIALS:
      out.print(F("no WiFi stored"));
      break;

    case OUTCOME_SETUP_BUTTON:
      out.print(F("setup mode"));
      break;
  }
  out.print(F("</dd>"));
}

}  // namespace

void begin() {
  // Flags accumulate until cleared, so clear them now and the next boot
  // reports only its own cause. CWSF is set to mark later resets as warm.
  g_rstsr0 = R_SYSTEM->RSTSR0;
  g_rstsr1 = R_SYSTEM->RSTSR1;
  g_rstsr2 = R_SYSTEM->RSTSR2;
  R_SYSTEM->RSTSR0 = 0;
  R_SYSTEM->RSTSR1 = 0;
  R_SYSTEM->RSTSR2 = 1;

  DataFlashBlockDevice::getInstance().read(&g_log, LOG_ADDR, sizeof(g_log));
  const bool valid = g_log.magic == LOG_MAGIC &&
                     g_log.version == LOG_VERSION &&
                     g_log.crc == logCrc(g_log) && g_log.count <= LOG_ENTRIES &&
                     g_log.next < LOG_ENTRIES;
  if (!valid) memset(&g_log, 0, sizeof(g_log));

  g_boot = g_log.boots + 1;
  LOG("[diag] boot %u, %s (RSTSR %02X %04X %02X)", g_boot, resetCause(),
      g_rstsr0, g_rstsr1, g_rstsr2);
}

void recordJoin(Trigger trigger, Outcome outcome, const Join &join) {
  // An unreachable network fails a setup-mode retry every few minutes. Fold
  // those into one entry so they cannot push the boot that started it all
  // out of the log.
  if (trigger == TRIGGER_SETUP_RETRY && outcome == OUTCOME_FAILED &&
      g_log.count > 0) {
    Entry &last = g_log.entries[(g_log.next + LOG_ENTRIES - 1) % LOG_ENTRIES];
    if (last.boot == g_boot && last.trigger == trigger &&
        last.outcome == outcome) {
      if (last.repeats < UINT16_MAX) last.repeats++;
      save();
      return;
    }
  }

  Entry &e = append(trigger, outcome);
  e.attempts = join.attempts;
  memcpy(e.status, join.status, sizeof(e.status));
  e.rssi = join.rssi;
  e.channel = join.channel;
  e.networksSeen = join.networksSeen;
  if (join.ssidSeen) e.flags |= FLAG_SSID_SEEN;
  e.seconds = join.seconds;
  save();
}

void recordSetupButton() {
  append(TRIGGER_BUTTON, OUTCOME_SETUP_BUTTON);
  save();
}

void clockSynced() {
  const uint32_t now = timesource::epochUtc();
  const uint32_t uptime = millis() / 1000;
  bool changed = false;

  for (uint8_t i = 0; i < g_log.count; i++) {
    Entry &e = g_log.entries[i];
    if (e.boot != g_boot || (e.flags & FLAG_DATED)) continue;
    e.epoch = now - (uptime - e.uptimeSeconds);
    e.flags |= FLAG_DATED;
    changed = true;
  }
  if (changed) save();
}

void printHtml(Print &out) {
  for (uint8_t i = 0; i < g_log.count; i++) {
    const uint8_t idx = (g_log.next + LOG_ENTRIES - 1 - i) % LOG_ENTRIES;
    printEntry(out, g_log.entries[idx]);
  }
}

const char *resetCause() { return causeFor(g_rstsr0, g_rstsr1, g_rstsr2); }

}  // namespace diag
