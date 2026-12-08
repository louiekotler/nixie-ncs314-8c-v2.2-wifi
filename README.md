# Nixie Clock — NCS314-8C on Arduino UNO R4 WiFi

Firmware for a [GRA & AFCH NCS314-8C v2.2](https://github.com/afch/NixeTubesShieldNCS314_8C)
nine-tube nixie shield running on an Arduino UNO R4 WiFi. It shows local time
and local outdoor temperature, both pulled over WiFi, and is configured from a
web page — no reflashing to change networks or move house.

**To open the clock's settings page, go to <http://nixie.local>.**

```
[0][1]  [2][3]  [4][5]    [6][6]  [F]
  hh      mm      ss       value  unit
```

The left six tubes always show the time. The right three are a data panel that
rotates every five seconds, the symbol tube naming what the digits mean:

| | | |
|---|---|---|
| `66 F` | temperature | °F |
| `60 A` | air quality | US AQI |
| `06 V` | UV index | |
| `04 S` | wind speed | mph |
| `66 H` | humidity | % |

Pick which of those take part on the settings page — any subset, in any
combination. Choose one and it simply stays put; clear them all and the clock
shows nothing but the time. The choice is stored and survives a power cut.

## What it does

- **Time** from NTP, accurate to a few tens of milliseconds, and backed up to
  the shield's DS3231 so a power cut doesn't lose it.
- **Conditions** from [Open-Meteo](https://open-meteo.com) — free, no API key:
  temperature, air quality, UV index, wind speed and humidity, cycling on the
  tubes and individually selectable. The same request returns a DST-correct
  UTC offset for the coordinates, so there is no timezone database and no
  daylight-saving logic to get wrong. A screen also drops out of the rotation
  while its reading is unavailable.
- **Location** detected from your IP on first boot, overridable with exact
  coordinates on the web page.
- **Vegas protocol** — every tube flips through all ten digits in unison to
  stop unused cathodes going dim from poisoning. It runs on the clock rather
  than on a timer since boot: by default at :00, :10, :20 … for 10 seconds,
  spinning at a steady 150 ms a digit before braking into its landing like a
  slot machine. There is a button on the web page to run it on demand.
- **RGB backlight** — off, solid colour, slow cycle, or **sun position**: the
  colour tracks the sun's elevation at the clock's own coordinates. Red at
  sunrise and sunset, through orange to yellow at solar noon, then red through
  purple to deep blue at solar midnight.
- **Three shield buttons** for the things you'd want without a phone in hand,
  including a single press that blacks out every light on the board.

## Getting started

You need [PlatformIO](https://platformio.org/install) (`brew install platformio`).

```bash
pio run -t upload            # build and flash the silent release build
pio device monitor           # serial, for the debug build
```

**Close any serial monitor before flashing.** Uploading resets the board by
opening its USB port at 1200 baud, so a process holding that port makes the
upload fail with `No device found`. Measured over 17 trials: 14/14 succeed
with the port free, 0/3 with a monitor attached. It is not a timing race and
retrying does not help — if a retry seems to fix it, a monitor just exited.

**If the board stops appearing as a serial port at all**, a failed upload has
probably left the application flash partly erased, so nothing boots and USB
never starts. Watch for PlatformIO auto-detecting some *other* USB serial
device — that is the tell. **Double-tap the RESET button** to force the
bootloader, which enumerates on its own regardless of what is in flash, then
upload again. Nothing is damaged; flash is always rewritable.

**An upload can report success and still leave the board in its bootloader**,
so the new sketch never starts: no serial output, no network. It happened in
2 of about 14 uploads with the port left alone, and in 3 of 3 when a command
was written to the port 3 seconds after the upload. To check, send `V#` at
least 20 seconds after an upload: a reply of
`Arduino Bootloader (SAM-BA extended)` means it is stuck, and uploading again
starts the sketch.

> ⚠️ Power everything down before attaching or removing the shield — it
> generates ~170 V for the tubes. The shield also needs its own 9–12 V supply
> on the barrel jack; USB alone will not run the high-voltage converter.

### First-time setup

1. On first boot the clock finds no credentials and starts its own WiFi network
   called **`NixieClock-Setup`**. The tubes go dark and both separator dots flash
   rapidly so you can tell from across the room.
2. Join that network from a phone or laptop. The setup page should open by
   itself, the same way a hotel or airport WiFi login does. If it doesn't,
   browse to **<http://192.168.4.1>** — that address is fixed, so it works
   before the clock is on any network.
3. Enter your WiFi details and press Save. The clock reconnects and starts
   showing the time.
4. From then on, reach it at **<http://nixie.local>** — see below.

The page opens on its own because the clock answers every DNS lookup with its
own address while it is the access point. A phone checks for a captive portal
by fetching a known URL right after joining; that probe lands on the clock's
web server instead, and the unexpected reply is what makes the sign-in sheet
appear. Some desktop browsers are less eager about this than phones are, hence
the fallback address.

## Connecting to the clock

### <http://nixie.local>

That is the everyday answer. The clock advertises the name `nixie` over mDNS,
so the address follows it around — a new DHCP lease, a router reboot, or a
different network all leave the name working. Bookmark it and ignore the IP.

The page shows the current time, temperature, signal strength and both
addresses, and it is where every setting lives.

### If `.local` doesn't resolve

mDNS is built into macOS, iOS and Windows 10+. It is unreliable on Android, and
some routers block multicast on guest networks. Two fallbacks, both dependable:

**Find it by IP.** Look for the clock in your router's client list. The status
page also prints the address if you can reach it by any other means.

**Hold SET (labelled MODE) for two seconds.** The clock leaves your network and brings up its
own, `NixieClock-Setup`, serving the same page at a fixed **192.168.4.1**. This
needs no router, no DHCP and no name resolution, so it works even when nothing
else does — including when you have changed your network's name and the clock
can no longer join it.

That last one is the guarantee: there is no state the clock can get into where
you need a USB cable to recover it.

## Buttons

The board labels SET as **MODE**.

| Button | Action |
|--------|--------|
| SET (hold 2s) | Return to `NixieClock-Setup` mode |
| UP | All illumination on / off — tubes, separator dots and backlight together |
| DOWN | Cycle backlight mode |

## Builds

| Environment | Use |
|-------------|-----|
| `release` (default) | Ships headless. No serial output at all. |
| `debug` | Serial logging at 115200. Send any byte for a status dump. |

```bash
pio run -e debug -t upload
pio device monitor
```

In the debug build any serial byte prints a status dump, and `t` runs the
hardware self-test: each backlight channel alone, then every cathode on every
tube, then each tube by itself. That is the quickest way to tell a dead tube
from a dead cathode from a wiring mistake.

`pio device monitor` needs a TTY, so it fails from a script or CI. Drive the
port with PlatformIO's own Python (which is where pyserial lives) if you need
that:

```bash
"$(pio system info --json-output \
   | python3 -c 'import json,sys; print(json.load(sys.stdin)["python_exe"]["value"])')"
```

A healthy boot looks like this:

```
[main] NCS314-8C nixie clock
[main] driver: HV5122
[main] settings loaded
[net] connecting to <your network>
[net] connected, ip 192.168.5.33
[time] SNTP sync, epoch 1786327210.516 (rtt 167 ms)
[weather] geolocated to Seattle 47.6100,-122.3300
[weather] 67 F, aqi 64, uv 0, wind 6 mph, rh 66%
```

## Layout

```
src/
  main.cpp        orchestration; composes the display each pass
  Config.*        settings struct, persisted to emulated EEPROM
  Display.*       shift-register frame builder and SPI shift-out
  Glyphs.h        tube positions, digit masks, symbol-tube constants
  Effects.*       Vegas protocol sweep, RGB backlight
  TimeSource.*    NTP, onboard RTC, DS3231 backup
  Weather.*       Open-Meteo fetch, IP geolocation
  Net.*           station / access point, HTTP client
  WebConfig.*     the settings web page
  Buttons.*       debounce and press detection
  CaptivePortal.* DNS redirect that pops the setup page on joining
  SelfTest.*      backlight and cathode walk-through
  SolarColor.*    sun elevation -> backlight colour
  Log.*           serial logging, compiled out in release
  Diag.*          connection log in data flash, shown on the web page
docs/hardware.md  pin map, shift-register frame format, glyph tables
```

Solar elevation comes from
[louie9479/SolarPosition](https://github.com/louie9479/SolarPosition), pulled
by `lib_deps` and pinned to a commit. That fork adds the solar noon and solar
midnight extremes that the colour mapping normalises against.

`docs/hardware.md` is the one to read before touching `Display.cpp` — it
documents the 96-bit frame layout and the HV5122 / HV5222 difference.

## Hardware references

- [Vendor firmware and documentation](https://github.com/afch/NixeTubesShieldNCS314_8C)
  — GRA & AFCH's own source for the shield, the origin of the pin assignments
  and the shift-register frame format used here.
- [Shield schematic](https://gra-afch.com/download/43712/) — NCS314 series.
- [UNO R4 WiFi datasheet](https://docs.arduino.cc/resources/datasheets/ABX00087-datasheet.pdf)
  — pinout, power tree and the 6–24 V VIN range.

## Notes

Everything below was learned the hard way on real hardware. `CLAUDE.md` has
the same list with more of the reasoning; `docs/hardware.md` has the pin map
and frame format.

**Hardware**

- The UNO R4 runs its GPIO at **5 V** deliberately, to stay shield-compatible,
  so the HV5122 drivers need no level shifting. That was the main risk in
  moving off the ATmega, and it is a non-issue.
- **The tubes are not multiplexed.** Three daisy-chained latching shift
  registers hold the display, so a missed refresh holds the last frame instead
  of blanking, and a blocking network call is visually harmless.
- **RGB is D9 red, D6 green, D3 blue.** The vendor's variable names are right
  and its inline comments (`9-g`, `6-b`, `3-r`) are wrong.
- A strap on D8 selects HV5122 or HV5222, which shift in opposite directions.
  This unit reads HV5122; the software bit-reversal branch for the other has
  never run on real hardware.
- **Cathodes need roughly 150 ms to strike** on old tubes. The Vegas sweep
  first ran at 50 ms and digits silently failed to light — which also defeated
  the anti-poisoning, since a cathode that never lights gets no benefit. Do not
  speed it up without watching real tubes.
- A **single dark tube is almost certainly mechanical**. The display code has
  no per-tube special cases, so software cannot fail on exactly one position.
  Wiggle it in its socket first.
- The symbol tube is an **IN-19B**; see `src/Glyphs.h` for the glyph indices.

**Platform**

- **Do not use the RA4M1's own RTC.** This board fits no 32.768 kHz crystal, so
  it runs off the internal oscillator and gained 1–2 seconds an hour. Time is
  kept against `millis()` (12 MHz crystal) anchored to NTP, with the shield's
  DS3231 as the cold-boot and power-loss backup.
- **Time comes from a real SNTP query over UDP**, not `WiFi.getTime()`, which
  returns whole seconds only and reads 0 for several seconds after joining.
  Querying directly recovers the sub-second fraction and lets half the round
  trip be subtracted — about 20 ms against an NTP-synced Mac, versus ±500 ms.
- **`WL_CONNECTED` precedes the DHCP lease.** Wait for a non-zero
  `WiFi.localIP()` or requests go out from `0.0.0.0`.
- **The `EEPROM` library erases a 1 KB data-flash block for every byte it
  changes.** Fine for settings that rarely change; anything written routinely
  goes to its own block through `DataFlashBlockDevice` in one erase and one
  program, which also keeps a write torn by power loss away from the settings.
- **Sockets do not survive a switch between station and access point.**
  `WiFiServer::begin()` does nothing while a socket is open, and mDNS keeps
  its socket too, so both carried on polling the old interface, each poll
  waiting out the modem's 10 s timeout. Setup mode reached from a live
  connection ran one loop pass every ten seconds, dots frozen. Restart both
  on every mode switch.
- **A bad flash looks like a hardware fault**: fast display flicker, no serial,
  no network — with the uploader having reported success. Reflash the identical
  binary before suspecting power or wiring.
- The `cmsis-dap` upload protocol does not work here. Use the default.

**Design**

- **Never put a side effect in a `LOG()` argument.** The macro compiles to
  nothing in the release build and takes the side effect with it. Calling
  `configLoad()` inside one meant settings were never read in release, leaving
  every field zero — which reads as illumination off and no WiFi credentials,
  so the clock sat dark and offline. It only broke in the one build with no
  serial output to explain itself.
- **A cached reading must carry the time it was taken.** Keeping the fastest of
  several NTP samples and then anchoring it to "now" put the clock 4.2 seconds
  slow. The tell was a 2 ms spread around a large constant offset: tight spread
  with a big bias means a bookkeeping bug, not jitter.
- **One HTTP-only host must not disable TLS everywhere.** `net::httpGet` takes
  an `allowTls` argument because ip-api.com's free tier has no TLS, and without
  it that failure marked TLS broken for Open-Meteo too. Open-Meteo is fine over
  HTTPS.
- **The tubes are driven by a timer interrupt, not the loop.** WiFiS3
  busy-waits inside its modem layer with no `yield()` hook, for up to ten
  seconds, so a loop-driven display visibly froze during network work — time
  still correct underneath, but the digits stopped and then jumped. The
  interrupt derives the time from the same `millis()` anchor and redraws at
  60 Hz regardless of what the loop is doing. Measured worst gap between
  redraws, across NTP and two HTTPS fetches: **17 ms**, one tick period.
- **Everything reaches the tubes through `face::setFrame()`.** Writing the
  display from anywhere else means fighting the interrupt for the SPI bus.
- **The loop is still single-threaded, so long work stalls the web server.**
  Only reconnect when credentials actually change, make any notice page's
  refresh delay cover how long the clock will be busy, and don't start a fetch
  during a Vegas sweep — it cannot start during a fetch, so deferring is
  enough to keep the two apart.
- **Setup mode must not be a dead end.** Once the clock fell back to its
  access point it stayed there for good, tubes blank, until someone noticed —
  after weeks of perfect running, a power cut that outlasted the router's
  reboot was enough. With credentials stored, an idle setup mode now retries
  the network every five minutes, holding off while the page is in use.
- **Join failures are kept across power cycles.** A clock switched off nightly
  boots daily, so the evidence of a failed join must outlive the next boot.
  The Diagnostics page (`/log`) shows each join: reset cause, the WiFi status
  every attempt ended on, and after a total failure whether the network was
  visible in a scan. A link without a DHCP lease counts as a failed attempt
  and is retried, and halfway through the attempts the modem's WiFi stack is
  reset in case it came up wedged.
- **Adding a field to `Settings` clears stored WiFi credentials**, since the
  struct is CRC'd as a unit. Adding a new *value* to an existing field is free
  — that is how the solar backlight mode and the humidity screen were added.
- **This is a rewrite, not a port.** The vendor firmware is an 1871-line sketch
  around a global menu state machine, targeting 8-bit AVR. Only the hardware
  protocol carried over.
