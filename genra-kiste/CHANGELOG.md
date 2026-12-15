# GENRA Kiste – changelog

### 2.1.1 (15 Dec 2026, test build, no release)
- Fix: pressing a PAD crashed Rack. The worker thread asked Rack for the patch's folder, which only the UI thread may
  do; the UI thread now keeps that folder for it.

### 2.1.0 (15 Dec 2026, test build, no release)
- **PADS** instead of DRUMS: 8 pads keep loops (empty: keep the loop playing; full: play it in time), with 8 trigger
  inputs; right-click: keep again, clear, save the loop as WAV raw or as heard (`KEEP\Loops`). Saved with the patch.
- **COLOR**: FILTER (DJ), DRIVE (tape), CRUSH (old samplers), PUNCH (compressor).
- MP3 tags (ID3v2 and v1) for genre, year, artist and title; the own folder is scanned once more for them.
- FIND and SYNC as tabs. The drum detection, its one-shots and the KICK / SNARE / HAT jacks are gone (old patches
  still load). 39 HP (sketch "Entwurf 7c").

### 2.0.0 (15 Dec 2026, first test build, no release)
- New module **KISTE** (29 HP, approved sketch "Entwurf 6"): records from the Internet Archive or the own music folder,
  GENRE / DECADE / RARE with a filter that opens when nothing matches, loops of 1, 2 or 4 bars (FIND: GROOVE, BREAK,
  MUSIC, ANY; LOOP, BACK, KEEP), STRETCH / REPITCH / SLICE / FREE, the record's drums as triggers and one-shots,
  DJ isolator with kills, VINYL, Follow GENRA (tempo, BARS, start/stop), CLOCK / RESET / RETRIG / GATE.
