# TheoryBoard firmware: TBOSS 2.9 + GENRA mode (test, 23 Dec 2026)

A fork of [TBOSS](https://github.com/armandhammer/TBOSS) 2.9 (GPL-3.0-or-later, by its authors) for the Irijule TheoryBoard
THY333. TBOSS is unchanged except for one more mode: **hold the root button C and 5 for half a second** and the board is a controller for GENRA
CHOP in VCV Rack (MAP-X, from GENRA CHOP 2.43.0). The same again: TBOSS plays on. After power-on it is always TBOSS.

- `theoryboard-genra-3.bin` - the firmware (test build, not an official TBOSS image).
- `genra-mode.patch` - all changes against TBOSS commit `3b150fb559954539268bde62a46ab537145ac771` (complete source: that
  commit + this patch).

## Installing
https://tboss.app/install in Chrome or Edge: *Save settings* first, then *Or use a file* with the .bin above. Update mode: unplug,
hold the top and the bottom key at the far left of the left half, plug in. Back to the official TBOSS the same way.

## Building
    git clone https://github.com/armandhammer/TBOSS && cd TBOSS
    git checkout 3b150fb559954539268bde62a46ab537145ac771 && git apply ../genra-mode.patch
    python3 scripts/tboss_build.py --toolchain <arm-none-eabi-gcc 14.2.1>/bin

## Protocol (plain MIDI messages, no SysEx)
See the head of `src/tb/genra.h` in the patch: pads = channel 1, note 24 * row + column; buttons = channel 2; colours, lights and
four lines of text come from the computer on channels 1-6; CC 119 on channel 16 = the mode.

## Changes
- 28 Dec 2026, third build: the resting pads in GENRA mode are up to about four times brighter, active ones about twice; the limit for
  all 96 lights together is unchanged (USB power).
- 23 Dec 2026, second build: C + 5 instead of 5 + 12 (those two share a touch chip, which reports only one button at a time);
  Settings > About shows `2.9 GENRA`.
