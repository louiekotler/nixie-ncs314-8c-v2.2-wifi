# Notes for agents working in this repo

Nixie clock firmware: GRA & AFCH NCS314-8C v2.2 shield on an Arduino UNO R4
WiFi.

**Read the Notes section of `README.md` first.** It lists every hardware and
platform trap found while bringing this board up, and it is the single source
of truth for them — do not duplicate that list here. `docs/hardware.md` has the
pin map, the shift-register frame format and the glyph tables; read it before
touching anything that drives the tubes.

This file adds what an agent needs on top of that: how to build and observe the
thing, the conventions to write to, and where each rule lives in the code.

## Commands

The clock is at `http://nixie.local` once it is on a network, or `192.168.4.1`
in setup mode.

```bash
pio run -t upload           # build + flash release (silent)
pio run -e debug -t upload  # build + flash debug (serial logging)
pio device monitor          # serial
pio run -e release          # build only
```

**Close every serial monitor before flashing** — see the README for why, and
for the trial numbers. `lsof /dev/cu.usbmodem*` shows who is holding the port.
Do not switch to the `cmsis-dap` upload protocol; openocd's flash driver
arguments are wrong for this board and it fails with `** Programming Failed **`.

If the board's port disappears entirely, a failed upload has left the
application flash partly erased so nothing boots and USB never enumerates.
PlatformIO will auto-detect some unrelated USB serial device instead — that is
the tell. Ask the user to double-tap RESET to force the bootloader; it is not
recoverable from software alone.

A successful upload does not prove the sketch is running: now and then the
board stays in its bootloader (see the README). Before handing the board back,
confirm the clock's page answers or a debug build prints, and upload again if
not. Do not write to the port in the first seconds after an upload.

In debug builds any serial byte dumps status and `t` runs the hardware
self-test. `pio device monitor` needs a TTY, so drive the port with
PlatformIO's own Python if you are scripting — that is where pyserial lives:

```bash
"$(pio system info --json-output \
   | python3 -c 'import json,sys; print(json.load(sys.stdin)["python_exe"]["value"])')"
```

## Conventions

- **Comments stay short**, and only where they help. Explain *why*, especially
  non-obvious hardware and protocol constraints. Don't narrate control flow.
- **Write impersonally.** No names, no attribution; this should read as though
  anyone might maintain it.
- **The release build emits nothing on serial.** The clock runs headless and
  the web page is the real status interface. All logging goes through `Log.h`
  (`LOG`, `LOG_BEGIN`, `IF_DEBUG`), which compiles out unless `DEBUG_SERIAL`.
- **Nothing with a side effect may appear in a `LOG()` argument** — it vanishes
  with the macro in release. See the README for what that cost once.
- **Test the release build on hardware, not just debug.** They differ, and the
  differences surface in the build that cannot tell you what went wrong.

## Dependencies

`SolarPosition` comes from a fork over a **pinned git commit** in `lib_deps`,
not vendored into the tree. If you bump the pin, re-verify the solar colour
against an independent reference before trusting it.

`paulstoffregen/Time` is listed separately only because that fork ships no
`library.json` declaring it. If the fork ever gains one with a `dependencies`
entry, drop the explicit `Time` line.

## Where the README's rules live in the code

- **Master illumination.** `settings.displayOn` gates the tubes, the separator
  dots *and* the backlight, so the UP button blacks out the whole board.
  Anything new that lights up must respect it, and must also stay dark in
  access-point mode.
- **Settings layout.** `Settings` is CRC'd as a unit, so adding a field clears
  stored credentials. Adding a *value* to an existing field costs nothing —
  that is how `BACKLIGHT_SOLAR` and `SCREEN_HUMIDITY` were added. Prefer that,
  or write a migration.
- **Timekeeping.** `TimeSource` holds an epoch anchored to a `millis()`
  reading; `setSystemClock` takes an explicit `referenceMs` because an NTP
  sample kept by `ntp::queryBest` can be seconds old by the time it is applied.
  Getting that wrong is what put the clock 4.2 seconds slow behind a 2 ms
  spread. `Ntp.cpp` is the primary source, `WiFi.getTime()` the fallback.
- **HTTP.** `net::httpGet` takes an `allowTls` flag so one HTTP-only host
  cannot mark TLS broken for the rest.
- **Display ownership.** `Face` owns the tubes: a 60 Hz GPT timer interrupt
  redraws them and derives the time itself, because WiFiS3 busy-waits with no
  `yield()` hook and a loop-driven display froze for seconds during fetches.
  Publish through `face::setFrame()` and never touch `display::` directly, or
  two contexts end up driving SPI. Set `loopOwnsAll` when something drives all
  nine tubes itself — the sweep, the self-test, setup mode, illumination off.
  Ask for a timer channel via `get_available_timer`; AGT0 belongs to `millis()`
  and taking it stops the clock. The loop supplies *data* and the interrupt
  makes every *timing* decision — the data-panel rotation picks its slot from
  `LocalTime::epochLocal`, the same snapshot the digits come from, so all nine
  tubes change on one beat. Anything else that cycles should do the same. `face::worstTickGapMs()` in debug builds
  proves whether anything is still stalling the display.
- **Blocking work.** The loop is single-threaded, so anything slow stalls the
  web server. `applyForm` returns whether credentials changed and only then
  does `main` call `bringOnline()`; saving from the access point always
  reconnects, since leaving that mode is the point of the page. `sendNotice`
  takes its meta-refresh delay as an argument so a page never promises to come
  back sooner than the clock will be free.
- **Vegas dwell.** `VEGAS_DWELL_MS` in `Effects.cpp` is the one knob. Raising
  it is safe; lowering it silently stops old cathodes striking.
