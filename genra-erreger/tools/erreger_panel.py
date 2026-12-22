#!/usr/bin/env python3
"""Panel of ERREGER (GENRA Test, 22 Dec 2026), light (GENRA CHOP's RETRO look) and dark.
    erreger_panel.py            -> res/Erreger.svg, res/dark/Erreger.svg (text as paths), src/ErregerLayout.hpp
Approved sketch: Project-2501/entwuerfe/erreger/. Font rule: at least 1.8 mm, labels under knobs and jacks 2.0 mm; texts may
never overlap (checked). Coordinates in mm (44 HP)."""
import os, sys
from fontTools.pens.svgPathPen import SVGPathPen
from fontTools.pens.transformPen import TransformPen
from fontTools.ttLib import TTFont
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FD = "/usr/share/fonts/opentype/inter/"
FONTS = {k: TTFont(FD + "Inter-%s.otf" % v) for k, v in {600: "SemiBold", 700: "Bold", 800: "ExtraBold", 900: "Black"}.items()}
G = {k: (f.getGlyphSet(), f.getBestCmap(), f["head"].unitsPerEm, f["hmtx"]) for k, f in FONTS.items()}
W, H = 44 * 5.08, 128.5
LAY, FIELDS = {}, {}


def draw(dark):
    if dark:
        BG, PL, ED, BAND, INK, DIM, RING, BAR, TRAY, ACC, LCD, RED = ("#17181d", "#212329", "#34363f", "#2b2e37", "#e6e7ec", "#8a8d99",
            "#5a5c66", "#212329", "#141519", "#35b8c6", "#07080a", "#ff4a4a")
    else:
        BG, PL, ED, BAND, INK, DIM, RING, BAR, TRAY, ACC, LCD, RED = ("#d8d1bf", "#cdc6b3", "#a9a290", "#3b3a38", "#3b3a38", "#6f6b62",
            "#8f8a7c", "#3b3a38", "#2a2928", "#1f7f8c", "#2a2928", "#c8312b")
    LT = "#ece7da" if not dark else "#e6e7ec"
    LDIM = "#b9b4a6" if not dark else "#8a8d99"
    o, boxes = [], []
    e = o.append

    def T(x, y, s, z=2.0, c=None, w=700, a="middle", sp=0.2, check=True):
        gs, cm, upm, hm = G[w]
        k = z / upm
        gl = [cm[ord(ch)] for ch in s]
        tw = sum(hm[g][0] * k + sp for g in gl) - sp
        cx = x - (tw / 2 if a == "middle" else tw if a == "end" else 0)
        x0, p = cx, []
        for g in gl:
            pen = SVGPathPen(gs)
            gs[g].draw(TransformPen(pen, (k, 0, 0, -k, cx, y)))
            p.append(pen.getCommands())
            cx += hm[g][0] * k + sp
        e('<path fill="%s" d="%s"/>' % (c or INK, " ".join(p)))
        b = (x0, y - z * 0.73, x0 + tw, y, s)
        for q in boxes:
            if b[0] < q[2] + 0.25 and q[0] < b[2] + 0.25 and b[1] < q[3] and q[1] < b[3]:
                sys.exit("overlap: %s / %s" % (s, q[4]))
        if x0 < 1 or x0 + tw > W - 1:
            sys.exit("outside: " + s)
        boxes.append(b)
        return tw

    def R(x, y, w, h, r, f, s="none", sw=0.3):
        e('<rect x="%.2f" y="%.2f" width="%.2f" height="%.2f" rx="%s" fill="%s" stroke="%s" stroke-width="%s"/>' % (x, y, w, h, r, f, s, sw))

    def K(n, x, y, l, r=3.02, hot=False):
        LAY[n] = (x, y)
        e('<circle cx="%.2f" cy="%.2f" r="%.2f" fill="none" stroke="%s" stroke-width="0.3" stroke-dasharray="0.3 0.72" stroke-linecap="round"/>'
          % (x, y, r + 0.65, ACC if hot else RING))
        T(x, y + r + 3.05, l)

    def F(n, x, y, w, h=4.2):
        FIELDS[n] = (x, y, w, h)
        R(x, y, w, h, 0.7, LCD, ACC, 0.28)
        c = y + h / 2
        e('<polyline points="%.2f,%.2f %.2f,%.2f %.2f,%.2f" fill="none" stroke="%s" stroke-width="0.3" stroke-linecap="round" stroke-linejoin="round"/>'
          % (x + w - 2.9, c - 0.4, x + w - 2.1, c + 0.45, x + w - 1.3, c - 0.4, "#4fc3d0"))

    def B(n, x, y, w, h):
        FIELDS[n] = (x, y, w, h)
        R(x, y, w, h, 0.8, TRAY)

    def S(x, y, w, h, t):
        R(x, y, w, h, 1.2, PL, ED, 0.25)
        R(x, y, w, 5.8, 1.2, BAND)
        R(x, y, w, 0.7, 0.35, ACC)
        if t:
            T(x + 1.8, y + 3.9, t, 2.0, LT, 800, "start", 0.45)

    def J(n, x, y, l, out=False):
        LAY[n] = (x, y)
        if out:
            R(x - 4.7, y - 4.2, 9.4, 11, 0.9, TRAY)
            R(x - 3.9, y - 4.2, 7.8, 0.55, 0.27, ACC)
        T(x, y + 5.75, l, 2.0, LT if out else ("#cfc9b9" if not dark else "#d9dbe2"), 700, "middle", 0.05)

    e('<svg xmlns="http://www.w3.org/2000/svg" width="%.2fmm" height="%smm" viewBox="0 0 %.2f %s">' % (W, H, W, H))
    e('<rect width="%.2f" height="%s" fill="%s"/>' % (W, H, BG))
    tw = T(4.5, 8.8, "ERREGER", 5.6, INK, 900, "start", 0.3)
    R(4.5 + tw + 1.8, 2.6, 0.9, 6.6, 0.2, RED)
    T(4.5 + tw + 4.6, 5.4, "GENRA CHOP", 2.0, INK, 800, "start", 0.45)
    T(4.5 + tw + 4.6, 8.8, "VA SYNTH · YOUR OWN ROM", 1.8, DIM, 700, "start", 0.3)
    F("CAT", 133, 3.2, 29, 5.6)
    F("PRESET", 163.5, 3.2, 57, 5.6)
    FIELDS["DISPLAY"] = (3, 11, 127, 20)
    R(3, 11, 127, 20, 1.4, LCD, ED, 0.4)
    # LFO
    x0 = 131.5
    S(x0, 11, W - 3 - x0, 20, "LFO")
    gw = (W - 3 - x0) / 3
    for i in range(3):
        x = x0 + i * gw
        F("LFO%dSHAPE" % (i + 1), x + 1.2, 18.8, 13)
        F("LFO%dDEST" % (i + 1), x + 1.2, 24.6, 13)
        K("LFO%dRATE" % (i + 1), x + 18.2, 22, "RATE", hot=True)
        K("LFO%dAMT" % (i + 1), x + 25.7, 22, "AMT")
        T(x + 22, 14.9, str(i + 1), 2.0, LT, 800)
    # oscillators, mixer, filter
    y, h = 32.3, 31
    r1, r2 = y + 11.2, y + 23.2

    def grid(x, w, rows):
        for j, row in enumerate(rows):
            for i, c in enumerate(row):
                if c:
                    K(c[0], x + w * (i + 0.5) / len(row), (r1, r2)[j], c[1], hot=(i == 0 and j == 0))
    x = 3
    S(x, y, 33, h, "OSC 1")
    F("O1MODE", x + 12.5, y + 1.2, 19.3, 3.9)
    grid(x, 33, [[("O1SHAPE", "SHAPE"), ("O1WAVE", "WAVE"), ("O1PW", "PW")], [("O1SEMI", "SEMI"), ("O1FORM", "FORM"), ("O1KEY", "KEY")]])
    x += 34.5
    S(x, y, 33, h, "OSC 2")
    F("O2MODE", x + 12.5, y + 1.2, 19.3, 3.9)
    grid(x, 33, [[("O2SHAPE", "SHAPE"), ("O2WAVE", "WAVE"), ("O2PW", "PW")], [("O2SEMI", "SEMI"), ("O2DET", "DETUNE"), ("O2FM", "FM")]])
    x += 34.5
    S(x, y, 25, h, "OSC 3")
    F("O3MODE", x + 12.0, y + 1.2, 12.0, 3.9)
    grid(x, 25, [[("O3LEVEL", "LEVEL"), ("O3SEMI", "SEMI")], [("O3DET", "DETUNE"), None]])
    B("SYNC", x + 14.35, r2 - 2.6, 8.8, 5.2)
    T(x + 18.75, r2 + 6.07, "SYNC")
    x += 26.5
    S(x, y, 43.5, h, "MIXER")
    grid(x, 43.5, [[("OSCBAL", "OSC 1/2"), ("SUB", "SUB"), ("NOISE", "NOISE"), ("RING", "RING")],
                   [("OSCVOL", "VOL"), ("PUNCH", "PUNCH"), ("COLOR", "COLOR"), ("PAN", "PAN")]])
    x += 45
    w = W - 3 - x
    S(x, y, w, h, "FILTER")
    F("F1TYPE", x + 15, y + 1.2, 29, 3.9)
    F("F2TYPE", x + 46, y + 1.2, w - 47.5, 3.9)
    K("CUT1", x + 9, y + 13.3, "CUTOFF 1", 4.8, True)
    K("CUT2", x + 25.5, y + 13.3, "CUTOFF 2", 4.8, True)
    F("ROUTING", x + 3, y + 24.6, 28.5, 4.6)
    for j, row in enumerate([[("RES1", "RES 1"), ("RES2", "RES 2"), ("FENV1", "ENV 1"), ("FENV2", "ENV 2")],
                             [("FBAL", "BAL"), ("SATUR", "DRIVE"), ("FKEY", "KEY"), ("FVEL", "VEL")]]):
        for i, c in enumerate(row):
            K(c[0], x + 39 + i * 10.9, (r1, r2)[j], c[1])
    # envelopes, unison + arp, effects
    y = 64.6
    r1, r2 = y + 11.2, y + 23.2
    S(3, y, 62, h, "ENVELOPES")
    for j, (n, p) in enumerate([("FILTER", "F"), ("AMP", "A")]):
        T(5, (r1, r2)[j] + 0.7, n, 1.9, ACC, 800, "start", 0.2)
        for i, l in enumerate(["A", "D", "S", "SLOPE", "R"]):
            K(p + "ENV_" + l, 20.5 + i * 9.9, (r1, r2)[j], l)
    x = 66.5
    S(x, y, 42, h, "UNISON")
    T(x + 40.2, y + 3.9, "+ ARP", 2.0, LT, 800, "end", 0.4)
    for i, (n, l) in enumerate([("UNIVOICES", "VOICES"), ("UNIDET", "DETUNE"), ("UNISPREAD", "SPREAD")]):
        K(n, x + 7 + i * 14, r1, l, hot=(i == 0))
    F("ARPMODE", x + 1.4, r2 - 2.3, 15.0, 4.6)
    T(x + 8.4, r2 + 6.07, "ARP")
    K("ARPOCT", x + 23, r2, "OCT")
    K("ARPGATE", x + 35, r2, "GATE")
    x = 110
    w = W - 3 - x
    S(x, y, w, h, "")
    c = w / 6
    for i, (n, k, a, b) in enumerate([("DIST", "DIST", "AMT", "TONE"), ("CHAR", "CHAR", "AMT", "TUNE"), ("CHORUS", "CHO", "MIX", "RATE"),
                                      ("PHASER", "PHA", "MIX", "RATE"), ("DELAY", "DEL", "MIX", "TIME"), ("REVERB", "REV", "MIX", "TIME")]):
        X = x + i * c
        T(X + c / 2, y + 3.9, n, 2.0, LT, 800, "middle", 0.3)
        F(k + "TYPE", X + 1, y + 7, c - 2)
        K(k + "_A", X + c * 0.27, y + 16.6, a, hot=True)
        K(k + "_B", X + c * 0.75, y + 16.6, b)
        B(k + "ON", X + 1.4, y + 25.6, c - 2.8, 3.8)
        if i:
            R(X - 0.1, y + 7, 0.2, 22.3, 0, ED)
    # jacks
    R(3, 96.8, W - 6, 29.8, 1.2, BAR)
    Y1, Y2, P = 102.9, 117.7, 10.4

    def tray(x, n, col):
        R(x - 5, Y1 - 4.6, n * P - 0.4, 11.4, 1, TRAY)
        R(x - 4, Y1 - 4.6, n * P - 2.4, 0.5, 0.25, col)
    tray(9, 6, "#1f5a62")
    for i, l in enumerate(["V/OCT", "GATE", "VEL", "ACC", "SLIDE", "MOD"]):
        J("IN_" + l.replace("/", ""), 9 + i * P, Y1, l)
    tray(74.4, 2, RING)
    J("IN_CLOCK", 74.4, Y1, "CLOCK")
    J("IN_RESET", 84.8, Y1, "RESET")
    J("IN_BEND", 98.2, Y1, "BEND")
    for i, (n, l) in enumerate([("CUT1", "CUT 1"), ("CUT2", "CUT 2"), ("RES", "RES"), ("WAVE1", "WAVE 1"), ("WAVE2", "WAVE 2"), ("BAL", "OSC 1/2"), ("FM", "FM")]):
        J("CV_" + n, 9 + i * P, Y2, l)
    T(9 + 3 * P, Y2 - 4.9, "CV IN", 1.8, LDIM)
    J("IN_L", 87.8, Y2, "IN L")
    J("IN_R", 98.2, Y2, "IN R")
    T(93, Y2 - 4.9, "EXT IN", 1.8, LDIM)
    J("OUT_L", 203.8, Y2, "L", True)
    J("OUT_R", 214.2, Y2, "R", True)
    e("</svg>")
    return "\n".join(o)


for d, p in ((False, "res/Erreger.svg"), (True, "res/dark/Erreger.svg")):
    open(os.path.join(ROOT, p), "w").write(draw(d) + "\n")
with open(os.path.join(ROOT, "src/ErregerLayout.hpp"), "w") as f:
    f.write("// SPDX-License-Identifier: GPL-3.0-only\n// Generated by tools/erreger_panel.py (mm)\n#pragma once\nnamespace erlay {\n")
    for n, p in LAY.items():
        f.write("static const float %s[2] = {%.3ff, %.3ff};\n" % ((n,) + p))
    for n, p in FIELDS.items():
        f.write("static const float F_%s[4] = {%.3ff, %.3ff, %.3ff, %.3ff};\n" % ((n,) + p))
    f.write("}\n")
