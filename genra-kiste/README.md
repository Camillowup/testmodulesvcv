# GENRA Kiste (test plugin)

**KISTE** – a crate digger for VCV Rack in the GENRA look (29 HP). Press NEXT and KISTE pulls a record, finds a good
loop of 1, 2 or 4 bars and plays it in time. Inspired by the plugin DIG by Ramzoid.

![KISTE](docs/panels/kiste.png)

## Crates
- **ARCHIVE** – the Internet Archive (public search and downloads, no login). Right-click › *Online search* turns it off.
- **LOCAL** – your own music folder (right-click › *Local folder …*). It is scanned once in the background (tags are not
  read yet: genre and decade come from folder and file names); a scan that stopped goes on where it was.
- **BOTH** – either; if one finds nothing, the other.
- Nothing matches GENRE and DECADE: the filter opens (first the decade, then the genre) and the display says so.
- The next record is fetched in the background, so NEXT is quick. **KEEP** copies the record into the keep folder
  (default `D:\Samples\KISTE`); kept records count as part of LOCAL.

## Panel
- **DIG** – NEXT (new record), LOOP (another place in the same record), BACK (one step back), KEEP.
  **FIND**: GROOVE (drums with music), BREAK (drums, little music), MUSIC (little or no drums), ANY.
- **SEARCH** – GENRE, DECADE, BARS (FOLLOW / 1 / 2 / 4), SOURCE, RARE (well known … the deep end), the turning record.
- **DRUMS** – SENS (detection), the levels of the record's KICK, SNARE, HAT one-shots.
- **EQ** – a DJ isolator: LOW / MID / HIGH (left: gone, middle: flat, right: +6 dB) with KILL buttons and gate inputs.
- **TEMPO · PLAY** – PITCH (semitones), START (fine, ±1 beat), VINYL (crackle and hiss), LEVEL.
  **SYNC**: STRETCH (tempo changes, pitch stays), REPITCH (like a record player), SLICE (each 16th starts in place),
  FREE (the record's own tempo).

## Time
- Right-click › **Follow GENRA**: tempo, BARS and start/stop from GENRA CHOP or GENRA TECHNO, without cables.
- Else the **CLOCK** input (16ths, as GENRA's clock) with RESET; else the record's own tempo.
- **GATE**: the loop is heard while the gate is high and keeps running in time. **RETRIG** starts the loop again
  (right-click: at once, on the next beat, on the next bar). **VEL**: level.
- Changing BARS: the same record, cut again from the next beat.

## Jacks
In: GATE, VEL, CLOCK, RESET, RETRIG, NEXT, LOOP, START, PITCH (1 V/oct), KICK / SNARE / HAT (play the record's one-shots),
K LOW / K MID / K HIGH (kill gates). Out: KICK, SNARE, HAT (triggers on the record's drums), L, R.

## Build
```
make genra-src            # the GENRA family's shared parts (Genra-for-Vcv, branch umbau, shared/src)
make RACK_DIR=/path/to/Rack-SDK dist
```
Engine test without Rack: `g++ -O2 -std=c++11 -Idep -Isrc test/kiste_test.cpp src/kiste/KisteDsp.cpp -o kiste_test && ./kiste_test check`
(or `./kiste_test record.mp3 2` to analyse a real record and write its loops as WAV).

Third-party code: see [licenses/NOTICE.md](licenses/NOTICE.md) (dr_libs, Signalsmith Stretch). Licence: GPL-3.0-only.

Samples from records are not cleared by downloading them: clear a sample before you release music with it.
