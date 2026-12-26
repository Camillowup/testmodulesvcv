# GENRA FM

GENRA CHOP's generator as a groovebox for the **M-VAVE FM-1** (a pocket synth with a 240 × 240 screen, seven encoders, 14
buttons and 27 keys). First step: a **browser version** to try the layout and to compare the sounds. There is **no firmware for the
device yet**.

**Try it:** open `genra-fm.html` in Chrome or Edge (one file, works offline). PLAY starts; NEW makes the selected track again, NEW held
makes everything again; UNDO takes it back. Knobs: drag up and down, or the mouse wheel.

## What is in it

- **The generator of GENRA CHOP, unchanged** (`chop/src/hh` from [Genra-for-Vcv](https://github.com/Camillowup/Genra-for-Vcv)): 70 styles, DENS, grooves
  and modes, MOTIV, the song parts. No sample track: the FM-1 has 512 KB of RAM. The key is set by hand, the chords come from the style.
- **Two sound engines a track**, switched with KNOB1 on the page SOUND:

| Track | Engine 1 | Engine 2 |
| --- | --- | --- |
| DRUMS | SPLITTER (15 sets) | DRUM-X (the JIANT firmware's drum engine, 9 kits) |
| BASS | FM6 (the JIANT firmware's six-operator FM, 15 sounds) | BEBEN, slim (10 sounds) |
| MELODY, PADS | FM6 | FUNKE, slim (14 sounds) |

  The sounds follow the style until one is picked by hand (page SOUND, second press, KNOB2: back to the style's).

## Panel

| FM-1 | GENRA FM | |
| --- | --- | --- |
| SELECT / PRESETS / ALGORITHM | TRACK / STYLE / SOUND | |
| OCT – / OCT + | UNDO / NEW | hold NEW: everything (locked tracks stay) |
| HOME, SEL, SEQ, GLO, ARP, ENV, FX, SAVE | MAIN, TRACK, STEPS, STYLE, SONG, SOUND, FX, SAVE | TRACK, SOUND and FX have a second page (press again) |
| LFO / EDIT | LOCK / MUTE | of the selected track |
| KNOB1–4 | as the screen shows | |
| keys | play the track (PADS: one finger, a chord of the key); STEPS: the 16 white keys are the steps, the black ones pick the drum, the bar, CLR; SONG: jump to a row, load a form; SAVE: 1–8 load, 9–16 save | |

## Build

`GENRA=/path/to/genra-for-vcv sh build.sh` (branch `umbau`; needs `pip install ziglang pillow`) writes `genra-fm.html`. `sh build.sh test` builds and runs
the test without a browser: every style with both engines, every sound, lock, undo, the song, 30000 random moves.

- `core/` – everything but the platform: `App` (generator, sequencer, panel, screen), `Synth.hpp` (slim BEBEN and FUNKE, effects), `jcore.c` (DRUM-X, FM6)
- `web/` – the page and its glue; `tools/` – the font and the page packer

## Before it can go on the device

- RAM: the app takes about 690 KB here (eight undo steps, eight save slots, the full screen in memory). On the FM-1: slots in flash, fewer
  undo steps, the screen drawn in strips.
- The load is unknown: measured only on a computer.
- The hardware layer (screen, keys, audio, flash) and the way back to the official firmware.

## Licence

GPL-3.0-only. DRUM-X and FM6 are from JIANT FM by Juan Ignacio Antonucci (Juan Jiant), a fork of Felucca by Leo Kuroshita, Hügelton Instruments
(GPL-3.0-only; the FM core is msfa, Apache-2.0), used with permission. The screen font is Roboto Condensed (SIL Open Font License 1.1).
The corresponding source is this folder and Genra-for-Vcv. Not made by or connected with M-VAVE.
