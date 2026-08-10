# Hardware Reference — NCS314-8C v2.2 on UNO R4 WiFi

Everything here was derived from the vendor firmware
([afch/NixeTubesShieldNCS314_8C](https://github.com/afch/NixeTubesShieldNCS314_8C),
`Firmware/Source code/Hardware Version 2.x/`) and verified against the
[shield schematic](https://gra-afch.com/download/43712/).

## Why the UNO R4 works electrically

The Renesas RA4M1 on the UNO R4 is deliberately run at **5 V logic** so classic
shields keep working — see the
[shield compatibility note](https://docs.arduino.cc/tutorials/uno-r4-minima/shield-compatibility)
and the [UNO R4 WiFi datasheet](https://docs.arduino.cc/resources/datasheets/ABX00087-datasheet.pdf).
The HV5122's V_IH (~0.7 × VDD ≈ 3.5 V) is therefore satisfied and **no level
shifter is required**. This was the project's main go/no-go risk.

## Pin map

All shield pins are in the Uno form factor — nothing here was Mega-only.

| Pin | Function | Used? |
|-----|----------|-------|
| D2  | Buzzer | no |
| D3  | RGB backlight — blue channel (PWM) | yes |
| D4  | IR receiver | no |
| D6  | RGB backlight — green channel (PWM) | yes |
| D7  | DS18B20 1-Wire temperature | no — temperature comes from the network |
| D8  | **Register-type strap**, `INPUT_PULLUP`: LOW ⇒ HV5222, HIGH ⇒ HV5122 | yes |
| D9  | RGB backlight — red channel (PWM) | yes |
| D10 | **LE** — latch enable for the driver chain | yes |
| D11 | SPI MOSI → driver DATA | yes |
| D13 | SPI SCK → driver CLOCK | yes |
| A0  | SET button, active LOW | yes |
| A1  | DOWN button, active LOW | yes |
| A2  | UP button, active LOW | yes |
| A4/A5 | I²C → DS3231 RTC @ `0x68` | yes |

The vendor's source comments (`9-g`, `6-b`, `3-r`) contradict its own variable
names. **Verified on hardware 2026-08-09: the variable names are correct** —
D9 is red, D6 is green, D3 is blue. The comments are wrong; ignore them.

`pinUpperDots = 12` / `pinLowerDots = 8` appear in the vendor source but are
vestigial from the 6-tube NCS314 — every write to them is commented out, and
`pinLowerDots` collides with the D8 strap. The dots are driven from the shift
register instead (see below). Do not use those constants.

## Display: 3 × HV5122/HV5222, statically latched

The tubes are **not multiplexed**. Three daisy-chained 32-channel high-voltage
latching shift registers hold the display. The vendor's 60 Hz refresh loop
exists only so blink state updates — it is not a scan.

Practical consequence: **no timer ISR is needed**, and a blocking network call
does not blank the tubes. It only pauses the dot blink.

### Bus

SPI @ 2 MHz, **`SPI_MODE2`** (CPOL=1, CPHA=0). `LE` (D10) is driven LOW before
the 12 bytes and HIGH after, latching the frame.

### Frame — 96 bits, 3 × 32-bit words

Shifted **word 2 first** (it travels furthest down the chain). Per word:

| Bits  | Content |
|-------|---------|
| 0–9   | one-hot cathode select, **left** tube of the trio |
| 10–19 | one-hot cathode select, **middle** tube |
| 20–29 | one-hot cathode select, **right** tube |
| 30    | lower separator dot |
| 31    | upper separator dot |

A `1` on a register output turns a cathode **on**.

Tube assignment across the three words:

```
word 0:  [ h1   h2   m1 ]
word 1:  [ m2   s1   s2 ]
word 2:  [ t1   t2   sym]
          bits  bits  bits
          0-9   10-19 20-29
```

### Glyphs

Digit → bitmask is pure one-hot: `mask = 1 << digit`.

**Blank = `0x000`** — write no cathode at all. Valid on every tube, and simpler
than the vendor's trick of relying on unused glyph slots.

Tube 9 is a **symbol tube**. This clock has an **IN-19B**, whose glyph indices
are:

| Index | Glyph |
|-------|-------|
| 0 | S ← wind speed, mph |
| 1 | **F** ← temperature, °F |
| 2 | H ← humidity, percent |
| 3 | V ← UV index |
| 4 | T |
| 5 | A ← air quality, US AQI |
| 6 | Ω |
| 7 | Hz |
| 8, 9 | blank |

The lit letter labels whatever the two digits to its left are showing, so the
symbol tube is what makes a rotating data panel readable.

(The vendor's IN-19A ordering is different — `7` is °C, `2` is °F. If the symbol
tube is ever swapped, this table is the thing to change.)

### HV5122 vs HV5222

The two register families shift bits in opposite directions. The vendor handles
this by flipping the SPI peripheral to `LSBFIRST`. Renesas SPI `LSBFIRST`
support is unverified, so this firmware **always drives the bus MSBFIRST and
reverses bits in software** when the D8 strap reports HV5222.

## Display layout

Nine tubes, all lit simultaneously — no mode cycling needed:

```
[0][1]  [2][3]  [4][5]   [6][2]  [F]
  hh      mm      ss      temp   unit
        01:23:45          62°F
```

12-hour, leading zero lit. Separator dots blink at 1 Hz on even seconds.

## Power

⚠️ The shield generates **~170 V** for the tubes. Power down completely before
attaching or removing it. USB alone will not run the HV boost converter — the
shield needs its own 9–12 V supply on the barrel jack.
