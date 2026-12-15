# GENRA Kiste (test plugin)

**KISTE** – a crate digger for VCV Rack in the GENRA look (51 HP). Press NEXT and KISTE pulls a record, finds a good
loop of 1, 2 or 4 bars (or a whole part of the song) and plays it in time. Inspired by the plugin DIG by Ramzoid.

![KISTE](docs/panels/kiste.png)

## Crates
- **ARCHIVE** – the Internet Archive (public search and downloads, no login). Right-click › *Online search* turns it off.
- **LOCAL** – your own music folder (right-click › *Local folder*). It is scanned once in the background; a scan that
  stopped goes on where it was. Genre and year come from the MP3 tags (ID3), else from folder and file names. Each
  folder keeps its own index, so switching back to one chosen before needs no scan. **FOLDER** (in SEARCH) picks a part
  of it (one or two levels deep, e.g. `Punk` or `Punk/UK`) without a new scan.
- **BOTH** – either; if one finds nothing, the other.
- Nothing matches GENRE and DECADE: the filter opens (first the decade, then the genre) and the display says so.
- The next record is fetched in the background, so NEXT is quick. **KEEP** copies the record into the keep folder
  (default `D:\Samples\KISTE`); kept records count as part of LOCAL (not the WAV loops in `Loops`).

## Panel
- **DIG** – NEXT (new record), LOOP (another place in the same record), BACK (one step back), KEEP.
  **POSITION** moves the loop through the song, its length kept (on beats or bars: the BEAT / BAR button in the
  display; with PART from part to part). **BARS**: FOLLOW / 1 / 2 / 4 / PART (a whole part of the song: verse,
  chorus …). **REVERSE** plays it backwards. **FIND**: GROOVE (drums with music), BREAK (drums, little music), MUSIC
  (little or no drums), ANY, VOCAL (singing; rough), NO DRUMS (none at all), BASS (the bass in front). The tempo
  reading **AUTO / ½ / 1× / ×2**: the record in half or double time; AUTO takes the one nearer the tempo playing, so
  big stretches are avoided.
- **SEARCH** – GENRE, DECADE, FOLDER, SOURCE, RARE (well known … the deep end).
- **PADS** – 8 pads keep loops. An empty pad keeps the loop playing, a full one plays its loop (from the next beat,
  in time). Right-click a pad: keep the loop playing there instead, save its loop as WAV (raw: the record's tempo, no
  effects; as heard: the tempo now with EQ, COLOR, VINYL) into `KEEP\Loops`, clear it. The pads are saved with the patch.
  Right-click the module › *Clear all pads*.
- **STEMS** – DRUMS, BASS, VOCAL, OTHER: a level knob and MUTE each. Turning one (or right-click › *Split this loop
  now*) splits the loop playing with Demucs v4 (fine-tuned) in the background; the display shows the progress, then the
  loop as four lanes. The model (~340 MB) is downloaded once: right-click › *Download the stem model*. Split loops stay
  for BACK (the last 10) and on the pads (with the patch). Right-click a MUTE: save that stem as WAV; the module: all
  four (`KEEP\Stems`).
- **EQ** – a DJ isolator: LOW / MID / HIGH (left: gone, middle: flat, right: +6 dB) with KILL buttons and gate inputs.
- **COLOR** – FILTER (DJ: left low pass, right high pass, middle off), DRIVE (tape), CRUSH (MPC60 … SP-1200 … broken),
  PUNCH (compressor).
- **TEMPO · PLAY** – the SYNC tabs: STRETCH (tempo changes, pitch stays), REPITCH (like a record player), SLICE (each
  16th starts in place), FREE (the record's own tempo). PITCH (semitones), START (fine, ±1 beat), VINYL, LEVEL.

## Display
The whole record with its parts as coloured blocks (alike parts share a letter; `?` marks the guessed chorus) and the
loop's place; under it the loop with its bars and chords. On the right: artist, title, year, genre, source, the tempo,
the key and which loop or part plays.

## Time
- Right-click › **Follow GENRA**: tempo, BARS and start/stop from GENRA CHOP or GENRA TECHNO, without cables.
- Else the **CLOCK** input (16ths, as GENRA's clock) with RESET; else the record's own tempo.
- **GATE**: the loop is heard while the gate is high and keeps running in time. **RETRIG** starts the loop again
  (right-click: at once, on the next beat, on the next bar). **VEL**: level.
- Changing BARS, FIND, POSITION or the tempo reading: the same record, cut again from the next beat.

## Jacks
In: PAD 1–8 (play a full pad), GATE, VEL, CLOCK, RESET, RETRIG, NEXT, LOOP, POS (±5 V: POSITION's range), START,
PITCH (1 V/oct),
K LOW / K MID / K HIGH (kill gates), M DRUM / M BASS / M VOX / M OTH (stem mute gates). Out: DRUMS, BASS, VOCAL,
OTHER (each stem; stereo as 2 channels), L, R.

## GENRA CHOP
KISTE keeps the loop playing ready for GENRA CHOP (the record's tempo, its stems as mixed). In GENRA CHOP: right-click
› *Receive the loop from KISTE* – it is copied into the patch and chopped like any sample.

## Build
```
make genra-src            # the GENRA family's shared parts (Genra-for-Vcv, branch umbau, shared/src)
make RACK_DIR=/path/to/Rack-SDK dist
```
Engine test without Rack: `g++ -O2 -std=c++11 -Idep -Isrc test/kiste_test.cpp src/kiste/KisteDsp.cpp src/kiste/KisteTags.cpp -o kiste_test && ./kiste_test check`
(or `./kiste_test record.mp3 2` to analyse a real record and write its loops as WAV).

Third-party code: see [licenses/NOTICE.md](licenses/NOTICE.md) (dr_libs, Signalsmith Stretch, demucs.cpp; the stem
model is downloaded separately). Building needs Eigen (MSYS2: `mingw-w64-x86_64-eigen3`; `make EIGEN_DIR=…`). Licence: GPL-3.0-only.

Samples from records are not cleared by downloading them: clear a sample before you release music with it.
