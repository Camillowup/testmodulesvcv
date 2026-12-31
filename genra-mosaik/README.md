# GENRA MOSAIK

A sample becomes a keyboard. MOSAIK cuts a song, a vocal or a loop into slices, finds the pitch of each one and lays it
on its key. A test plugin of its own for VCV Rack (Windows build under Actions › *Build GENRA Mosaik* › Artifacts); it can
be installed without the other GENRA plugins.

## Getting a sample in
- **KISTE** (SOURCE): takes the loop playing in KISTE. Press NEXT there and the same melody plays with the new record,
  about a second later. What is muted in KISTE's STEMS is not in the sample.
- **FILE / FOLDER**: LOAD, FOLDER, or drop files or a folder on the module (WAV, MP3, FLAC; up to 64 files and 10 minutes,
  all on one keyboard).
- **STEM**: FULL, or VOCAL / BASS / OTHER of KISTE's loop. MOSAIK does not split anything itself: in KISTE press GENERATE
  STEMS, then right-click › Save all four stems as WAV. Without them it plays FULL.

Clear single notes (vocals, bass, horns, leads) work best. Chords and full songs go by their strongest note; slices without
a clear note, such as drums, are grey and left out.

## Playing
| Control | What it does |
|---|---|
| SLICE | long slices (left) to short ones (right) |
| VARIETY | 0: always the clearest slice of a key; up: more and more slices take turns |
| MAX TRANSP | how far a slice may be retuned for a missing note (dashed keys). Beyond that, a note of GENRA CHOP's chord that is in the sample plays instead |
| OCTAVE, TUNE, LEVEL | as they say |
| MONO / POLY | one voice, or eight |
| SHOT / HOLD | the slice once, or as long as the key is held |
| ADSR | in SHOT only ATTACK and DECAY count (DECAY fully up: the slice as it is) |

A new MOSAIK follows GENRA CHOP's melody (right-click › Follow for the pads or off). With cables in V/OCT and GATE you
play along while GENRA CHOP goes on. Click a key or a slice in the display to hear it.

TUNE CV is 1 V/oct; the other CV inputs cover their knob's whole range with 10 V.

## Building
`make genra-src && make RACK_DIR=<Rack SDK> dist`. Engine test without Rack:
`g++ -O2 -std=c++17 test/engine_test.cpp src/MosaikDsp.cpp -o test/engine_test && test/engine_test`.

GPL-3.0-only. Third-party code: `licenses/README.md`.
