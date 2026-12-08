# GENRA Beben VCV (test plugin)

**BEBEN** – a bass synth for the GENRA family, here as a test plugin of its own before it moves into the GENRA packages.

- **Three layers per voice:** SUB (SINE, 808, TRIANGLE, SQUARE SUB, CLEAN FM), BODY (ANALOG, REESE, ACID, UPRIGHT, E-BASS,
  PICK, SLAP) and TOP (FM GROWL, WAVETABLE, WOBBLE, FORMANT, NOISE, HOOVER), each with LEVEL, TONE, OCT and two knobs of its
  own (their meaning per model in the tooltips). FILTER on BODY and TOP: how much goes through the filter.
- **Filter** (GENRA MONO's eight models) with its own envelope; amp envelope with GLIDE.
- **LFO:** free or in time with the clock (1 bar to 1/64, dotted and triplets), six shapes, three targets.
- **FX:** four slots in a row (DRIVE, CRUSH, MOD, EQ, SPACE, DYNAMICS, each with types), FX MACRO knobs, SUB › FX, DRY / WET.
- **Voices:** MONO, LEGATO or POLY (4). **Outputs:** L, R, SUB (patched: the SUB leaves L/R), ENV.
- **Wavetables:** five built in; your own WAV wavetables (2048 samples per frame) from a folder: right-click › Choose the
  wavetable folder. TOP › WAVETABLE: GROWL moves through the table, MOTION chooses the table.
- **Presets:** sorted by kind of bass (808 / SUB, REESE, ACID, ANALOG, FINGER, PICK, SLAP, UPRIGHT, FM, GROWL / WOBBLE,
  WAVETABLE); right-click › Save preset as.
- **GENRA:** follows GENRA CHOP or GENRA TECHNO without cables (right-click › Follow › BASS).

Build: `make genra-src && make RACK_DIR=<Rack SDK> dist`. License GPL-3.0-only.
