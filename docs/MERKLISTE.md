# Merkliste GENRA Test (offen)

Nur Offenes für dieses Testplugin. Die grosse Merkliste der Familie liegt im GENRA-Repo (`docs/MERKLISTE.md` in
Camillowup/Genra-for-Vcv), die Regeln fürs Aussehen in dessen `docs/DESIGN.md`. Gebaut wird erst, wenn ausdrücklich
„bauen“ kommt; vorher wird jedes Panel als Entwurf gezeigt.

## Regel: Look wie die Vorlagen

Alle Module sollen aussehen wie **GENRA MONO, GRUND, FUNKE und SCHMELZ**: Preset-Feld im Kopf (Mausrad wechselt),
Display über die volle Breite, Sektionen mit Farblinie, der wichtigste Regler gross mit gepunktetem Ring in der
Akzentfarbe, Werte im Display statt unter den Reglern, alle Buchsen unten in zwei Reihen (GENRA-Leiste und CV oben,
Ausgänge auf farbigen Platten unten). Tasten gross genug (wie im MATH-Muster), Schriften überlappen nie, Panels so
schmal wie möglich. Alle Dropdown-Felder wechseln auch per Mausrad.

## Stand

- 26.12.2026: **GENRA FM**, Browser-Version (Ordner `genra-fm1/`): GENRA CHOPs Generator als Groovebox fürs M-VAVE FM-1, zwei Klangmaschinen pro
  Spur zum Vergleichen (SPLITTER/DRUM-X, FM6/BEBEN, FM6/FUNKE). Noch keine Firmware fürs Gerät.
- 22.12.2026: **GENRA Hirn 2.1.0** (Entwurf 3): Schalter STYLE, PATT, LOOP, KIT, BREAK; lernt auch von KISTE, SCHLAG und
  BREAK; Ordner je Art per Rechtsklick; UNDO für alles. Braucht GENRA CHOP 2.42.0 (Anschluss `hirnDo` in dataFromJson).
- 31.12.2026: **GENRA Mosaik 2.0.0** (Ordner `genra-mosaik/`, eigenes Test-Plugin, 32 HP): MOSAIK, ein Sample als Tastatur nach Vorbild
  Mental Note (Many Heads). In Rack prüfen: Loop aus KISTE (auch NEXT), eigene Songs/Vocals/Ordner, Follow CHOP und gleichzeitig live
  spielen, SHOT/HOLD, Lautstärke, Klang der 12 Presets. Später evtl. nach GENRA CHOP umziehen (dann hier raus, samt `mosaik.yml`).
  Wunsch für KISTE (braucht GENRA-CHOP-Bau): Stems von selbst übergeben, heute nur über „Save all four stems as WAV“ oder MUTE.
- 17.12.2026: **GENRA Hirn 2.0.0** (Ordner `genra-hirn/`): HIRN, die KI neben GENRA CHOP (Entwurf 1). Lernt Stil, BPM und
  Sample-Ordner aus Bastians Entscheidungen, schlägt vor (ERA/STYLE-Felder und BPM von GENRA CHOP), UNDO, FORGET.
  Von aussen: den Ordner kann HIRN nur anzeigen, nicht laden. Später: 9. Seite in MAP-PUSH.

Zurzeit keine Module (2.8.0): MATH, KURBEL, SWARM, LIED, CANTA, MIAOU, SAURUS, FUMI, KESSEL und KESSEL FX sind getestet
und mit GENRA 2.38.0 nach GENRA Instruments umgezogen. Ihre offenen Punkte (CANTA: „Arme hoch im Refrain“ und
Verbeugung am Ende; KESSEL: MIDI-Eingang im Modul) stehen jetzt in der Merkliste im GENRA-Repo.

## GENRA CHOP

Im eigenen Repo `Camillowup/Genra-Chop` (Merkliste dort in `docs/MERKLISTE.md`).

## GENRA GLANZ (eigenes Plugin in `genra-glanz/`, seit 19. Nov. 2026)
- 2.0.0 gebaut (Test): in Rack prüfen, ob jede Szene flüssig läuft und mit GENRA in den Spurfarben reagiert.
- Später: weitere Szenen (immer hinten anhängen), z. B. KALEIDOSKOP, Wellen-Landschaft, Akkordkreis.

## GENRA NEON (eigenes Plugin in `genra-neon/`, seit 19. Nov. 2026)
Neon als Überbegriff: neue Module im NEON-TERRAIN-Look kommen hierher (Name deutsch, alles andere Englisch).
Entwürfe im Archiv: `genra-neon/docs/archiv/` (dort auch die Ideen BIEST, Cyberdeck und Atom-Terminal).
- 2.0.0 gebaut (Test): WELLE und NEBEL in Rack prüfen – Klang der Presets (gleich laut? die perkussiven sind etwas
  leiser), Follow mit GENRA und GENRA TECHNO, MIDI-MAP (auch Preset-Feld), eigene WAV-Wavetables (SET ROOT FOLDER,
  Unterordner, TABLE bleibt am Ordnerende), MUTATE/UNDO/INIT, FREEZE, CPU bei vielen Stimmen (NEBEL ADDITIVE).
- Merkliste: Idee BIEST-Look (Maul-Display, Augen-Regler) behalten.
- 2.1.0 gebaut (Test): WOGE, PULS, GLAS, FLUT in Rack prüfen – Klang und Lautstärke der Presets (die rhythmischen
  PULS-Presets sind von Natur aus etwas leiser), Malen in GLAS (Werkzeuge, rechte Maustaste, SNAP, LINE), GLAS REC mit
  einem Eingang, FLUT-Gezeit (SYNC/FREE, TIME), PULS-Modi CLOCK/FREE/NOTE und die Masken-Schritte, CPU.
- 2.1.1 gebaut (Test): WELLE/NEBEL – Preset-Wechsel ohne Knacken (auch Mausrad), Spitzen unter 5 V, LEVEL-Regler,
  schmale Panels (WELLE 34 HP, NEBEL 35 HP, CV-Buchsen unter den Reglern; alte Patches laden, Buchsen sitzen neu).
  WOGE/PULS/GLAS/FLUT: Presets neu ausgesteuert (Spitzen unter 5 V statt bis 8 V; einige PULS-Presets leiser).
- Offen für WOGE, PULS, GLAS, FLUT: Schutz gegen Knacken beim Preset-Wechsel wie in WELLE/NEBEL, LEVEL-Regler
  (fehlt bei WOGE, PULS, GLAS), schmale Panels mit CV-Buchsen unter den Reglern (Panel-Entwurf zuerst zeigen).
- Warteliste PULS: Clock-Multiplikator (×2 … ×64 bis in den Ton, taktfest).
- Offen: NEBEL nach dem Laniakea Pro gebaut – Bastian prüft, wie nah es dran ist (eigene Module gehören hierher).

## GENRA KEHLE (eigenes Test-Plugin in `genra-kehle/`, seit 20. Nov. 2026)
Neon-Vocoder KEHLE (24 HP, NEON-TERRAIN). Bleibt einzeln, bis er funktioniert; dann Umzug nach GENRA Neon Punk
(`genra-neon/`, Branch `neon-punk`) und im selben Schritt hier raus (Plugin und Workflow `kehle.yml` entfernen).
- 2.0.0 gebaut (Test): in Rack prüfen – Stimme über Rack's Audio-Modul in MOD, Träger extern (SCHMELZ in CAR L/R)
  und eingebaut (V/OCT + GATE, Follow GENRA, ohne Kabel C-Moll), alle acht CHARACTER und ihre Figuren, FORMANT/SHIFT,
  SIBIL, FREEZE, HOLD, Lautstärke der 16 Presets mit echter Stimme (ausgesteuert nur mit einer Test-Stimme), CPU.

## GENRA BEBEN VCV (umgezogen)
Seit 14./15. Dez. 2026 in GENRA CHOP und GENRA TECHNO (Genra-for-Vcv, `shared/src/beben/`, Version 2.0.1); Plugin
`genra-beben/` und `beben.yml` hier entfernt. Offen dort: **K-WASUB als BODY-Modell**, Presets nach Gehör prüfen.

## GENRA KISTE (eigenes Test-Plugin in `genra-kiste/`, seit 15. Dez. 2026)
Plattenkiste KISTE nach Vorbild DIG (Ramzoid), 29 HP, Entwurf 6 (Project-2501/entwuerfe/kiste). Gemeinsame Teile aus
Genra-for-Vcv **umbau** `shared/src` (wie GENRA CHOP/TECHNO, sonst passt der Link-Hub nicht). Testbuild nur Windows.
- 2.0.0 gebaut (Test): in Rack prüfen – NEXT mit ARCHIVE (Internet Archive) und LOCAL (Musikordner, Scan), Filter
  lockern, Loop-Suche GROOVE/BREAK/MUSIC/ANY, LOOP/BACK/KEEP, Follow GENRA (Tempo, BARS, Start/Stop) und CLOCK,
  STRETCH/REPITCH/SLICE/FREE, Drum-Trigger und One-Shots, Isolator mit Kills, VINYL, GATE/RETRIG, Display, Plattenteller.
- 2.0.0: Loops klingen laut Bastian recht gut (15.12.).
- 2.1.0 gebaut (Test): PADS (8, im Patch gespeichert, WAV roh/wie gehört nach KEEP\Loops), COLOR (FILTER, DRIVE,
  CRUSH, PUNCH), ID3-Tags, FIND/SYNC als Tabs, Drum-Erkennung raus; 39 HP (Entwurf 7c). In Rack prüfen.
- 2.2.0 gebaut (Test, Entwurf 9): FIND-Liste mit VOCAL/NO DRUMS/BASS, Tempo-Lesart AUTO/½/1×/×2, BARS-Regler mit
  PART (Song-Teile A B A …, Chorus geraten), POSITION (+ CV POS, BEAT/BAR im Display), REVERSE, Tonart + Akkorde im
  Display (für CHOP später), Takt-Eins über Akkordwechsel, FOLDER ohne Neu-Scan (eigener Index pro Ordner), CRUSH
  wärmer, feiner dehnen ab 25 %, Clear all pads. In Rack prüfen (v. a. Poppen bei grossen Sprüngen, PART an echten Songs).
- 2.3.0 gebaut (Test, 16.12., blind): STEMS mit Demucs (htdemucs_ft über demucs.cpp, Modell per Rechtsklick laden,
  Trennen auf Wunsch mit %-Anzeige), 4 Pegel + MUTE + Gates + Ausgänge, Stems für BACK (letzte 10) und auf PADS,
  Speichern per Rechtsklick; Loop für GENRA CHOP bereit (CHOP 2.33.0: Rechtsklick › Receive the loop from KISTE).
  In Rack prüfen: Download, Dauer der Trennung, Klang, Übergabe. Für einen Release: Eigen auch für Mac/Linux.
- Später: KISTE ins Plugin GENRA CHOP umziehen (nach erfolgreichem Test), Loop als Chop-Sample an GENRA CHOP (Akkorde
  und Tonart dort), Groove ans Hauptmodul, Stems mit KI (nur wenn sie wirklich gut klingen; dann als Hauptteil des Panels, jeder
  Stem einzeln abspeicherbar; Entwurf 10; nur auf Wunsch trennen mit %-Anzeige, manuell speichern), Filter COUNTRY, FLAC-Tags.

## GENRA KRATZ VCV (eigenes Test-Plugin in `genra-kratz/`, seit 24. Nov. 2026)
Scratch-Modul KRATZ (24 HP, Look von GENRA TECHNO). Bleibt einzeln, bis es funktioniert; dann Umzug ins Plugin
GENRA TECHNO (Repo Technogen; dort die eigene Kopie von Follow/Link statt `genra/Follow.cpp`) und im selben Schritt hier
raus (Plugin und Workflow `kratz.yml` entfernen).
- 2.0.0 gebaut (Test): in Rack prüfen – Laden (Root wie SCHLAG), REC, Plattenteller, LVL/SCR mit MIDI-Fadern, alle
  Muster, HOLD/SLIP/LOOP/REV, Cues, MOTION, SYNC mit GENRA (VIN/STR), TUNE KEY/BASS, Tonart-/Tempo-Erkennung, CPU.
- 2.1.0 gebaut (Test): Bewegung ohne Kratzen (Maus/Jog/SCR verteilt), HOLD hält immer, 33 Phrasen (Flex-Beat-Stil,
  LOOP / HOLD / ONE SHOT). In Rack prüfen, ob es jetzt nach Scratch klingt und die Phrasen im Takt bleiben.
- Später (braucht Umbau in GENRA): GENRA richtet sich nach dem Sample; Melodie aus Samples herauslesen (evtl. MOTIV).

