#!/usr/bin/env python3
"""The panel of KISTE (the crate digger, GENRA Test) in the GENRA look (tools/gpanel.py). 2.3: sketch 10 without SAVE and
BEST (Project-2501/entwuerfe/kiste/kiste_entwurf10.png; Bastian 15.12.2026: save by right-click, only the best model):
STEMS (DRUMS, BASS, VOCAL, OTHER: level + MUTE), mute gates M DRUM .. M OTH, an output per stem. Before: sketch 9.

Usage:  kiste_panel.py real           -> res/Kiste.svg (text as paths) + src/kiste/KisteLayout.hpp (mm)
        kiste_panel.py preview OUT.png
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gpanel  # noqa: E402
from gpanel import TXT, DIM  # noqa: E402,F401

ACC = "#2ec4b6"
SPEC = dict(
    name="KISTE", sub="GENRA · CRATE DIGGER", subshort="CRATE DIGGER", acc=ACC, preset="01  SOUL 70S", screen=160,
    rows=[
        [dict(title="DIG", sidew=28, sidefields=[[("FIND", "GROOVE", "FIND")], [("TIME", "", "")]],
              cols=[[("button", "NEXT", "NEXT")], [("button", "LOOP", "LOOP")], [("button", "BACK", "BACK")],
                    [("button", "KEEP", "KEEP")], [("small", "POS", "POSITION")], [("small", "BARSK", "BARS")],
                    [("button", "REV", "REVERSE")]]),
         dict(title="SEARCH", sidew=52, left=True, sidefields=[[("GENRE", "SOUL", "GENRE"), ("DECADE", "1970S", "DECADE")],
                                                              [("FOLDER", "PUNK", "FOLDER"), ("SOURCE", "LOCAL", "SOURCE")]],
              cols=[[("small", "RARE", "RARE")]])],
        [dict(title="PADS", cols=[[("button", "PAD1", "1"), ("button", "PAD5", "5")],
                                  [("button", "PAD2", "2"), ("button", "PAD6", "6")],
                                  [("button", "PAD3", "3"), ("button", "PAD7", "7")],
                                  [("button", "PAD4", "4"), ("button", "PAD8", "8")]]),
         dict(title="STEMS", cols=[[("knob", "SDR", "DRUMS"), ("button", "MDR", "MUTE")],
                                   [("knob", "SBS", "BASS"), ("button", "MBS", "MUTE")],
                                   [("knob", "SVO", "VOCAL"), ("button", "MVO", "MUTE")],
                                   [("knob", "SOT", "OTHER"), ("button", "MOT", "MUTE")]]),
         dict(title="EQ", cols=[[("knob", "EQLOW", "LOW"), ("button", "KLOW", "KILL")],
                                [("knob", "EQMID", "MID"), ("button", "KMID", "KILL")],
                                [("knob", "EQHIGH", "HIGH"), ("button", "KHIGH", "KILL")]]),
         dict(title="COLOR", cols=[[("small", "FILTER", "FILTER"), ("small", "CRUSH", "CRUSH")],
                                   [("small", "DRIVE", "DRIVE"), ("small", "PUNCH", "PUNCH")]]),
         dict(title="TEMPO · PLAY", cols=[[("knob", "PITCH", "PITCH")], [("small", "START", "START")], [("small", "DUST", "VINYL")],
                                          [("small", "LEVEL", "LEVEL")]],
              field=("SYNC", "", ""))],
    ],
    strip=[("GATE", "GATE"), ("VEL", "VEL")], sync=[("CLOCK", "CLOCK"), ("RESET", "RESET"), ("RETRIG", "RETRIG")],
    cvs=[[("NEXT_IN", "NEXT"), ("LOOP_IN", "LOOP"), ("POS_IN", "POS"), ("START_IN", "START"), ("PITCH_IN", "PITCH")],
         [("KLOW_IN", "K LOW"), ("KMID_IN", "K MID"), ("KHIGH_IN", "K HIGH")],
         [("MDR_IN", "M DRUM"), ("MBS_IN", "M BASS"), ("MVO_IN", "M VOX"), ("MOT_IN", "M OTH")],
         [("PI1", "PAD 1"), ("PI2", "PAD 2"), ("PI3", "PAD 3"), ("PI4", "PAD 4")],
         [("PI5", "PAD 5"), ("PI6", "PAD 6"), ("PI7", "PAD 7"), ("PI8", "PAD 8")]],
    nosplit=True, outs=[("O_DR", "DRUMS"), ("O_BS", "BASS"), ("O_VO", "VOCAL"), ("O_OT", "OTHER"), ("OUT_L", "L"), ("OUT_R", "R")])

# the jacks: PAD 1-4 above PAD 5-8, both at the start of their row
_jack_rows = gpanel.jack_rows


def _rows(spec, W):
    c = spec["cvs"]  # 0: the CV row, 1: kills, 2: stem mutes, 3: PAD 1-4, 4: PAD 5-8
    return [[("cv", c[3]), ("strip", spec["strip"]), ("sync", spec["sync"]), ("cv", c[0])],
            [("cv", c[4]), ("cv", c[1]), ("cv", c[2]), ("out", spec["outs"])]]


gpanel.jack_rows = _rows


def _draw_jacks(p, rows, W):
    """As gpanel.draw_jacks, but both rows start where the bottom one must (clear of the screws), so PAD 5-8 sit
    right under PAD 1-4."""
    g = gpanel
    n = len(rows)
    top = g.H - 0.7 - n * 11.9
    p.e(f'<rect x="3" y="{top:.2f}" width="{W - 6:.2f}" height="{n * 11.9 + 0.2:.2f}" rx="1.2" fill="{g.PLATE}"/>')
    for ri, r in enumerate(rows):
        y = top + 4.8 + ri * 11.9
        last = ri == n - 1
        x = 11.5
        right = W - 11.5 if last else W - 6
        for gi, (kind, items) in enumerate(r):
            if kind == "out":
                x = max(x, right - len(items) * 11.0)
                for i, (name, lb) in enumerate(items):
                    p.jack(name, x + 5.5 + i * 11.0, y, lb, True)
                x += len(items) * 11.0 + 2.3
            else:
                line = g.mix(p.acc, g.TRAY, 0.35) if kind == "strip" else (g.SYNC_LINE if kind == "sync" else None)
                p.tray(x, y, len(items), line)
                for i, (name, lb) in enumerate(items):
                    p.jack(name, x + g.SLOT / 2 + i * g.SLOT, y, lb)
                x += len(items) * g.SLOT + 2.3


gpanel.draw_jacks = _draw_jacks

# DIG and SEARCH are flat: their dropdowns sit beside the buttons and knobs, not above them
_sec_size, _draw_section = gpanel.sec_size, gpanel.draw_section


def _cw(c):
    return 11.4 if c[0][0] == "button" else gpanel.col_w(c)


def _size(s):
    if "sidefields" not in s:
        return _sec_size(s)
    w = sum(_cw(c) for c in s["cols"]) + s["sidew"] + 2 + 6
    h = 8.2 + max(max(gpanel.col_h(c) for c in s["cols"]), 7.5 * len(s["sidefields"])) + 0.6
    return w, h


def _draw(p, s, x, y, w, h):
    if "sidefields" not in s:
        return _draw_section(p, s, x, y, w, h)
    p.section(x, y, w, h, s["title"])
    cw_tot = sum(_cw(c) for c in s["cols"])
    fw_tot = w - 6 - 2 - cw_tot  # the fields take the spare room
    fx = x + 3 if s.get("left") else x + 3 + cw_tot + 2
    cx = x + 3 + fw_tot + 2 if s.get("left") else x + 3
    fy = y + 6.5
    for fr in s["sidefields"]:
        fw = (fw_tot - 2 * (len(fr) - 1)) / len(fr)
        for i, f in enumerate(fr):
            p.field(f[0], fx + i * (fw + 2), fy, fw, *f[1:])
        fy += 7.5
    for c in s["cols"]:
        cw = _cw(c)
        yy = y + 8.2
        for it in c:
            kind, name, label = it[0], it[1], it[2]
            if kind == "button":
                p.button(name, cx + cw / 2, yy + gpanel.CEN[kind], label)
            else:
                p.knob(kind, name, cx + cw / 2, yy + gpanel.CEN[kind], label)
            yy += gpanel.ITEM_H[kind]
        cx += cw


gpanel.sec_size, gpanel.draw_section = _size, _draw
p = gpanel.build(SPEC)

# ---- the preview only: what the module draws (display, tabs, record)
import math, random  # noqa: E402
from gpanel import mix  # noqa: E402,F401
A = {n: (x, y, kw) for k, n, x, y, kw in p.comps if k == "area"}
sx, sy, k = A["SCREEN"]; sw, sh = k["w"], k["h"]
random.seed(3)
oh = sh * 0.24
for i in range(220):
    x = sx + 1 + i * (sw - 2) / 220
    a = (0.3 + 0.7 * abs(math.sin(i * 0.07))) * random.uniform(0.5, 1) * oh * 0.45
    p.e(f'<line x1="{x:.2f}" y1="{sy + 1 + oh/2 - a:.2f}" x2="{x:.2f}" y2="{sy + 1 + oh/2 + a:.2f}" stroke="{DIM}" stroke-width="0.22"/>', mock=True)
lx0, lx1 = sx + 1 + (sw - 2) * 0.38, sx + 1 + (sw - 2) * 0.43
p.e(f'<rect x="{lx0:.2f}" y="{sy + 0.6:.2f}" width="{lx1 - lx0:.2f}" height="{oh + 0.8:.2f}" fill="{ACC}" opacity="0.35" stroke="{ACC}" stroke-width="0.25"/>', mock=True)
top = sy + oh + 1.6; bh = sh - oh - 4.6
# the loop as four stems, one lane each
STEMS = [("DRUMS", "#9b7ce8"), ("BASS", "#6cc46c"), ("VOCAL", "#e87ca8"), ("OTHER", "#2ec4b6")]
lane = bh / 4
for si, (nm, col) in enumerate(STEMS):
    cy = top + lane * (si + 0.5)
    muted = nm == "VOCAL"
    for i in range(200):
        x = sx + 9 + i * (sw - 10) / 200
        if nm == "DRUMS":
            a = (lane * 0.46 if i % 25 < 2 else (lane * 0.3 if i % 12 < 1 else lane * 0.06)) * random.uniform(0.6, 1)
        elif nm == "BASS":
            a = lane * 0.32 * abs(math.sin(i * 0.12)) * random.uniform(0.7, 1)
        elif nm == "VOCAL":
            a = lane * 0.38 * max(0, math.sin(i * 0.05)) * random.uniform(0.5, 1)
        else:
            a = lane * 0.22 * random.uniform(0.5, 1)
        p.e(f'<line x1="{x:.2f}" y1="{cy - a:.2f}" x2="{x:.2f}" y2="{cy + a:.2f}" stroke="{col}" stroke-width="0.3" '
            f'opacity="{0.25 if muted else 0.9}"/>', mock=True)
    p.text(sx + 1.2, cy + 0.45, nm, 1.05, DIM if muted else col, 700, "start", 0.1, mock=True)
px_ = sx + 1 + 0.41 * (sw - 2)
p.e(f'<line x1="{px_:.2f}" y1="{top:.2f}" x2="{px_:.2f}" y2="{top + bh:.2f}" stroke="#ffffff" stroke-width="0.35"/>', mock=True)
p.text(sx + 2, sy + sh - 0.7, "FOLLOW · 2 BARS · GROOVE · 96 → 92 BPM · STEMS · NEXT READY", 1.2, DIM, 600, "start", 0.2, mock=True)
# the BEAT / BAR button in the display (POSITION snaps to it)
bx, by, bw, bhh = sx + sw - 11.5, sy + sh - 2.9, 10.5, 2.5
p.e(f'<rect x="{bx:.2f}" y="{by:.2f}" width="{bw:.2f}" height="{bhh:.2f}" rx="0.6" fill="#15171c" stroke="#2c2e36" stroke-width="0.2"/>', mock=True)
p.e(f'<rect x="{bx + bw / 2:.2f}" y="{by + 0.2:.2f}" width="{bw / 2 - 0.2:.2f}" height="{bhh - 0.4:.2f}" rx="0.5" fill="{ACC}"/>', mock=True)
p.text(bx + bw / 4, by + 1.75, "BEAT", 1.1, TXT, 700, "middle", 0.15, mock=True)
p.text(bx + bw * 3 / 4, by + 1.75, "BAR", 1.1, "#0b0c0f", 700, "middle", 0.15, mock=True)
ix, iy, k = A["INFO"]
for i, (t, c) in enumerate([("THE CLASH", TXT), ("“LONDON CALLING” · 1979", ACC), ("PUNK · LOCAL", DIM),
                            ("134 BPM · G MAJ · LOOP 3 OF 11", DIM)]):
    p.text(ix + 1, iy + 2.6 + i * 2.45, t, 1.5, c, 600, "start", 0.25, mock=True)


def tabs(name, words, sel=0):
    fx, fy, fk = A[name]
    fw, fh = fk["w"], fk["h"]
    seg = fw / len(words)
    for i, t in enumerate(words):
        x = fx + i * seg
        on = i == sel
        p.e(f'<rect x="{x + 0.4:.2f}" y="{fy + 0.4:.2f}" width="{seg - 0.8:.2f}" height="{fh - 0.8:.2f}" rx="1" '
            f'fill="{ACC if on else "#15171c"}" stroke="{ACC if on else "#2c2e36"}" stroke-width="0.25"/>', mock=True)
        p.text(x + seg / 2, fy + fh / 2 + 0.6, t, 1.6, "#0b0c0f" if on else TXT, 700, "middle", 0.3, mock=True)


tabs("TIME", ["AUTO", "½", "1×", "×2"], 0)
tabs("SYNC", ["STRETCH", "REPITCH", "SLICE", "FREE"])
if not gpanel.preview(p, "Kiste"):
    open(os.path.join(gpanel.ROOT, "res", "Kiste.svg"), "w").write(gpanel.svg(p))
    hdr = ["// Generated by tools/kiste_panel.py - do not edit", "// Millimetres (the code converts with mm2px).",
           "#pragma once", gpanel.layout(p, None, "klayout", unit="mm"), ""]
    open(os.path.join(gpanel.ROOT, "src", "kiste", "KisteLayout.hpp"), "w").write("\n".join(hdr))
    print(f"Kiste: {p.hp} HP, written res/Kiste.svg src/kiste/KisteLayout.hpp")
