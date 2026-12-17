# GENRA HIRN (test plugin)

**HIRN** sits right of GENRA CHOP and learns from your decisions only - no sound analysis, no MIDI files fed in.

- **LEARN** (on by default): HIRN watches GENRA CHOP once a second. A style, BPM and sample folder you keep for 8 s or
  more counts (longer: a bit more; staying with it counts again every 90 s). **LOCK** in GENRA CHOP counts as good,
  **NEW ALL** as "not quite".
- **LIKE** / **SKIP**: say it directly. SKIP also goes to the next suggestion.
- **SUGGEST**: GENRA CHOP takes the suggestion shown as NEXT (its ERA and STYLE fields, then the BPM; with **PATT** a new
  pattern too). **UNDO** goes back. **SUGGEST WHAT**: STYLE, BPM, FOLDER (the folder is shown - load it in GENRA CHOP),
  PATT.
- **TASTE**: left = as you mostly do it, right = more surprise.
- **FORGET** (hold 2 s): everything learned goes.
- Jacks: LEARN (trigger: on/off), LIKE, SKIP, SUGG (triggers), TASTE (0..10 V, added).
- What HIRN learned: `GenraHirn/brain.json` in Rack's user folder - the same for every patch, kept through updates.
- Every button and the knob can be mapped (MIDI-MAP, MAP-X; a page on the Push 2 later).
- Right-click › Look: Auto / Light / Dark.

A test plugin of its own in GENRA Test: it reaches GENRA CHOP from outside (its parameters and its saved state).
