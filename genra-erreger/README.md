# GENRA ERREGER (test plugin)

**ERREGER** is a virtual analog synth for VCV Rack. It runs the original firmware of the Access Virus TI through the
emulation of [Gearmulator](https://github.com/dsp56300/gearmulator) (GPL-3.0, The Usual Suspects).

**No firmware and no sounds are included.** You need your own Virus TI firmware file.

## First start

- ERREGER looks for a folder whose name contains `OsTIrus` (the MPC plugin) on your Desktop, in `Desktop/MASTERBRAIN`,
  `Desktop/MASTERBRAIN/MPC Plugins`, Documents and Downloads, and copies its firmware, presets (`.xpl`) and banks
  (`.mid`, `.syx`) into Rack's user folder (`Genra/Erreger`) once.
- Nothing found: right-click › *Choose the folder with firmware and sounds …*. Without presets of your own you get the
  sounds that are inside the firmware.

## Panel

- **Category** and **sound** at the top right: click for the list, wheel for the next one.
- Display pages: SOUND, MATRIX (six slots), ARP, SETUP (EXT IN, key mode, LFO clocks, volume, portamento, bend).
- Three oscillators, mixer, two filters, two envelopes, three LFOs, unison, arpeggiator, six effects. Everything a sound
  has beyond the panel is kept and saved with the patch.
- **CPU** in the display: how much of one processor core's time the emulation needs. *CPU LATE* counts up: more buffer
  (right-click › Buffer). The delay follows the audio device's block size by itself.
- One sound per module.

## Together with GENRA

- Right-click › Follow: plays a track of GENRA CHOP without cables, with its song (ABLAUF), clock, velocity, accent, slide.
- Every knob, field, key, the category and the sound list are Rack parameters: MIDI-MAP learns them all.
- Right-click › Look: Auto / Light / Dark.

## Building

`engine/` (CMake, C++17) builds `erreger-engine.dll` from an unchanged Gearmulator checkout; the plugin loads it from
`res/`. See `.github/workflows/erreger.yml`.

## Licence

GPL-3.0-only (`LICENSE`). Third-party parts: `licenses/README.md`. "Access" and "Virus" are names of their owners; this
plugin has no connection to them.
