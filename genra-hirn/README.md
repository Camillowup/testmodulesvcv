# GENRA HIRN (test plugin)

**HIRN** sits right of GENRA CHOP and learns from your decisions only - no sound analysis, no MIDI files fed in. It learns
from the modules that are in the patch; one that is missing teaches it nothing. LOOP, KIT, BREAK and the kept patterns need
GENRA CHOP 2.42.0 or later, the kinds of the tracks and the kind HIRN 2.43.0.

**What it learns, per style**
- **GENRA CHOP:** the style, BPM and sample folder you keep for 8 s or more (longer: a bit more; staying counts again every
  90 s). LOCK is good, NEW ALL "not quite". A pattern you lock (the L of a track, LOCK) or LIKE is remembered: the drums on
  their own, the bassline, melody, pads and chords together; the chop pattern too. The kind each track is set to counts as well.
- **KISTE:** songs that play on for 8 s, KEEP and a loop put on a PAD are good; on after a moment is "not quite". Also their
  genre and their tempo against the project's: 170 at 85 is double time, not a mistake.
- **SCHLAG:** the samples you keep on each track. RND ALL kept for 15 s is good, UNDO after it "not quite".
- **BREAK:** the loops you keep and their tempo against the project's, /2 and x2 pressed by hand too.

**SUGGEST** does what is lit under SUGGEST WHAT:
- **STYLE:** the next style, with the tempo you like in it.
- **PATT:** a new pattern (NEW ALL); towards HABIT more often drums, basslines and melodies you kept, moved to the key
  playing. Locked tracks stay.
- **LOOP:** KISTE fetches a loop that fits the tempo. What kind (FIND, BARS, GENRE, SOURCE, folder) stays KISTE's choice.
- **KIT:** new samples for SCHLAG's 8 tracks from the whole folder of each kind (Kicks, Snares ...), all packs in it; the
  track then stands on the pack the sample comes from.
- **BREAK:** a loop from Drum Loops and Breaks that fits the tempo, double time too; WARP goes on if it is needed.

**UNDO** goes back for all of it. **TASTE**: left = as you mostly do it, right = more surprise. **LIKE** / **SKIP** say it
directly; SKIP also goes to the next suggestion. **FORGET** (hold 2 s): everything learned goes.

**Folders** (right-click): one for each kind. Not set, HIRN finds them itself: from SCHLAG's folder up to the one named
after the kind ("Kicks"), else by name under GENRA's sample folder. WAV only.

- Jacks: LEARN (trigger: on/off), LIKE, SKIP, SUGG (triggers), TASTE (0..10 V, added).
- What HIRN learned: `GenraHirn/brain.json` and `patterns.json` in Rack's user folder - the same for every patch, kept
  through updates (2.0.0's file is carried over).
- Every button and the knob can be mapped (MIDI-MAP, MAP-X); page HIRN on the Push 2 (MAP-PUSH).
- Right-click › Look: Auto / Light / Dark.

A test plugin of its own in GENRA Test: it reaches the GENRA modules from outside (their parameters and saved state).
