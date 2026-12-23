# GENRA Hirn – Changelog

## 2.2.0 (23 Dec 2026, test build, no release)

- **BREAK gets double-time loops too:** 170 at 85 counts from the start; HIRN learns from your /2 and x2 (after 8 s) and sets
  WARP and /2 with its suggestion. BREAK reads 170 as 85, so /2 comes by itself only when the file's or folder's name has the tempo.
- **Learns the kind of every track per style** (STYLE, FOLLOW, ARP, the chop pattern ...) and suggests it with PATT; UNDO brings it back.
- **Feeds the new kind HIRN** of GENRA CHOP 2.43.0 on all five tracks with the patterns you kept, the chops' too.

## 2.1.0 (22 Dec 2026, test build, no release)

- **Draft 3:** the switches are STYLE, PATT, LOOP, KIT, BREAK; BPM and FOLDER went (STYLE brings the tempo you like in it).
- **Learns from KISTE, SCHLAG and BREAK too**, not only from GENRA CHOP, and remembers the patterns you keep (LOCK, LIKE).
- **LOOP:** KISTE fetches a loop that fits. **KIT:** samples for SCHLAG from the whole folder of each kind. **BREAK:** a loop
  that fits from Drum Loops and Breaks. **PATT** brings back patterns you kept, in the key playing.
- **Double time** is learned: 170 at 85 fits.
- **Folders** by right-click, or found by their names. **UNDO** goes back for everything a suggestion changed.
- What 2.0.0 learned is kept. LOOP, KIT, BREAK and the kept patterns need GENRA CHOP 2.42.0.

## 2.0.0 (17 Dec 2026, test build, no release)

- New: **HIRN**, the AI next to GENRA CHOP (draft 1): learns style, BPM and sample folder from your decisions (kept,
  LOCK, NEW ALL, LIKE, SKIP), suggests the next one (TASTE: habit … surprise), UNDO, FORGET; light and dark look.
