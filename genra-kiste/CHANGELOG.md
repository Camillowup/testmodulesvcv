# GENRA Kiste – changelog

### 2.2.0 (15 Dec 2026, test build, no release)
- New panel (sketch "Entwurf 9", 39 HP): no turning record; DIG and SEARCH are flat, so the wave display is taller and
  much wider (the whole record above, the loop below, the record's details on the right).
- **FIND** is a list: GROOVE, BREAK, MUSIC, ANY and new VOCAL (singing; rough, without stems), NO DRUMS (none at all),
  BASS (the bass alone or in front). Nothing of the kind in a record: MUSIC instead (the display says so).
- **Tempo reading** AUTO / ½ / 1× / ×2: half or double time; AUTO takes the one nearer the tempo playing, so a record at
  130 BPM plays at 80 as 65 → 80 instead of being stretched by 60 %.
- **BARS** is a knob in DIG: FOLLOW / 1 / 2 / 4 / **PART**. PART loops a whole part of the song: KISTE finds the parts
  (the bars compared by their notes and sound), names alike parts with the same letter (A B A B C B) and guesses the
  chorus; the parts show as coloured blocks over the record.
- **POSITION** (with CV input POS) moves the loop through the song, its length kept; on beats or bars (the BEAT / BAR
  button in the display); with PART from part to part.
- **REVERSE** plays the loop backwards (all SYNC ways; the raw WAV of a pad too).
- **Key and chords**: the record's key and the chord of each bar are found and shown (the key on the right, the chords
  over the loop) - for passing the loop to GENRA CHOP later.
- The downbeat: where kick on 1 and on 3 look alike, the chord changes decide (loops start on the one more often).
- **FOLDER** in SEARCH: a part of the local folder (one or two levels deep) from the index, no new scan. Each local
  folder keeps its own index: switching back (right-click › Local folder › chosen before) needs no scan.
- **CRUSH** warmer: a filter before the lower rate, the output filter after it, a softer converter edge, the low end kept
  (it got thin before).
- STRETCH: big jumps (over 25 %) are stretched with shorter, denser blocks (less fluttering and popping); small ones as
  before.
- Right-click › **Clear all pads** (with a second click to be sure).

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
