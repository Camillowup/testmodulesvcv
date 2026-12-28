# GENRA PLAY

GENRA as a firmware of its own for the **Polyend Play, Rev 1 (MK66)**: GENRA CHOP's generator (drums, bass, melody, pads,
songs, 70 styles, seeds), KISTE (loops out of your own music) and a break player, on 160 pads. First version, 28 Dec 2026.

> Unofficial, at your own risk, not affiliated with Polyend. It runs in a simulator and its audio code on an emulated
> Cortex-M4. **On a real Play (28 Dec 2026) the first file started and lit the pads, but the screen stayed
> blue, with 0.2 too; 0.3 sends the picture the way that is known to arrive, and has not been tried there yet.** It does not run on the Play Rev 2 or the Play+ (another processor).
> Nothing of Polyend's firmware is in it.

## The card
The Play's own card stays as it is. Samples are found in all of its folders and sorted by their names (kick, snare, rim,
clap, hats, tom, percussion, breaks). Add two folders for KISTE: `Music` (songs) and `Loops`. WAV only: 8, 16, 24, 32 bit,
8 to 96 kHz, mono or stereo. Subfolders appear on KISTE's folder pads. GENRA PLAY writes only its songs, `GENRA01.GPL` to
`GENRA16.GPL`, into the root of the card. Without a card it plays its own sounds.

## Finding your way
The pads have no labels, so the screen has them:
- **hold SHIFT**: what every pad does
- **hold the encoder**: what every knob and key does, with its value
- the right column: the pages MAIN, KISTE, BREAK, KIT, SOUND, FX, SONG, SEEDS
- the three columns before it: NEW, LOCK, MUTE for kick, snare, hats, break, bass, melody, pads, KISTE
- FILL = undo, PATTERNS = song, SAVE = save, COPY = copy the pattern (SHIFT + COPY pastes), VIEW = steps
- the keys: the upper left one makes something NEW on most pages, the middle one under the screen is PLAY

## The file
The Play's update menu lists only files in `Firmware` whose names begin with `PolyendPlay`, so do not rename it. For the emergency
update (reset button) leave exactly one `.ppf` in that folder.

## Build
`tools/get-sdk.sh`, then `make GENRA=/path/to/Genra-for-Vcv` (branch `umbau`) makes `build/PolyendPlay_GENRA_03.ppf`.
`make sim` builds the simulator, `make test` runs the checks, `test/m4.sh` counts the audio's instructions in QEMU.
- `core/` no platform code: `Dsp` (the interrupt), `App` (patterns, generators, song), `Store` (card, saving), `Lib` (sorting
  the card, tempo, key), `Panel` (pads, knobs), `Draw` (screen)
- `play/` the Play: start, display, card (reads long names), link script

Costs, from QEMU: a usual beat about a third of the processor's cycles if every instruction took one, everything at once up
to two thirds. Real cycles are more; when it gets tight the synths use fewer voices.

## Licence and thanks
GPL-3.0-only, as GENRA. Built on [moth-sdk / libplay](https://github.com/cliffordmanasseh/moth-sdk) by Clifford Manasseh
(MIT), which drives the Play's hardware; the link script and the knob and card handling follow it and
[Moth](https://github.com/cliffordmanasseh/moth). Font: Roboto Condensed (Google, Apache 2.0 / OFL).
"Polyend" and "Play" are trademarks of their owner.
