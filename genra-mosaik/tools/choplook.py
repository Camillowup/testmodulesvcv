"""Sketch: gpanel in GENRA CHOP's RETRO look (cream case, graphite bands, Akai red) with the font rule
(min 1.8 mm, labels under knobs / buttons / jacks 2.0 mm). Patches gpanel before build()."""
import os
import gpanel as g

DARKLOOK = os.environ.get("KDARK") == "1"
_orig = dict(text=g.Panel.text, knob=g.Panel.knob, button=g.Panel.button, jack=g.Panel.jack, stand_ins=g.stand_ins)

CASE, SECTION, EDGE = "#d8d1bf", "#cdc6b3", "#a9a290"
GRAPH, GRAPH_D, CREAM, RED = "#3b3a38", "#2a2928", "#ece7da", "#c8312b"
INK, INK_DIM, RING = "#3b3a38", "#6f6b62", "#8f8a7c"
LCD_TXT, LCD_DIM = "#ece7da", "#a8a397"

g.BG, g.PLATE, g.LINE, g.TXT, g.DIM, g.DARK = CASE, SECTION, GRAPH_D, INK, INK_DIM, GRAPH
g.TITLE, g.RING, g.TRAY, g.SYNC_LINE = INK, RING, GRAPH_D, "#8f8a7c"
JACKBAR = GRAPH
LBL = 2.0  # labels under knobs, buttons, jacks
BAND = 5.6  # the graphite band with the section title

_text = g.Panel.text


def text(self, x, y, s, size=1.8, color=None, weight=600, anchor="middle", sp=0.3, mock=False):
    if color is None:
        color = INK
    if mock and color == INK:  # text the module draws sits on graphite (display, fields)
        color = LCD_TXT
    if mock and color == INK_DIM:
        color = LCD_DIM
    _text(self, x, y, s, max(size, 1.8) if not mock else size, color, weight, anchor, sp, mock)


def ring(self, x, y, r, hot):
    self.e(f'<circle cx="{x:.2f}" cy="{y:.2f}" r="{r + 0.88:.2f}" fill="none" stroke="{RED if hot else RING}" '
           f'stroke-width="0.32" stroke-dasharray="0.32 0.72" stroke-linecap="round"/>')


def knob(self, kind, name, x, y, label, dyn=None):
    self.add(kind, name, x, y)
    self.ring(x, y, g.R[kind], kind == "large")
    self.text(x, y + g.R[kind] + 3.5, label, LBL, INK, 700, "middle", 0.25)


def button(self, name, x, y, label, light=True):
    self.add("lightbutton" if light else "button", name, x, y)
    self.text(x, y + g.R["button"] + 3.1, label, LBL, INK, 700, "middle", 0.25)


def field(self, name, x, y, w, a="", b=""):
    self.area(name, x, y, w, 5.4)
    self.e(f'<rect x="{x:.2f}" y="{y:.2f}" width="{w:.2f}" height="5.4" rx="0.9" fill="{GRAPH}"/>')
    self.e(f'<polyline points="{x + w - 4.2:.2f},{y + 2.1:.2f} {x + w - 3:.2f},{y + 3.4:.2f} {x + w - 1.8:.2f},{y + 2.1:.2f}" '
           f'fill="none" stroke="{LCD_DIM}" stroke-width="0.4" stroke-linecap="round" stroke-linejoin="round"/>')
    self.text(x + 2, y + 3.75, a, 1.9, INK, 700, "start", 0.35, mock=True)
    self.text(x + w - 6, y + 3.6, b, 1.5, INK_DIM, 600, "end", 0.25, mock=True)


def jack(self, name, x, y, label, out_=False):
    self.add("output" if out_ else "input", name, x, y)
    if out_:
        self.e(f'<rect x="{x - 4.7:.2f}" y="{y - 4.2:.2f}" width="9.4" height="11.0" rx="0.9" fill="{GRAPH_D}"/>')
        self.e(f'<rect x="{x - 3.9:.2f}" y="{y - 4.2:.2f}" width="7.8" height="0.5" rx="0.25" fill="{RED}"/>')
    _text(self, x, y + 5.8, label, LBL, CREAM if out_ else "#cfc9b9", 700, "middle", 0.15)


def tray(self, x, y, n, line=None):
    w = n * g.SLOT
    self.e(f'<rect x="{x + 0.3:.2f}" y="{y - 4.6:.2f}" width="{w - 0.6:.2f}" height="11.3" rx="1" fill="{GRAPH_D}"/>')
    if line:
        self.e(f'<rect x="{x + 1.2:.2f}" y="{y - 4.6:.2f}" width="{w - 2.4:.2f}" height="0.5" rx="0.25" fill="{line}"/>')


def section(self, x, y, w, h, title, dyn=None):
    self.e(f'<rect x="{x:.2f}" y="{y:.2f}" width="{w:.2f}" height="{h:.2f}" rx="1.2" fill="{SECTION}" stroke="{EDGE}" stroke-width="0.3"/>')
    self.e(f'<path d="M{x:.2f},{y + BAND:.2f} V{y + 1.2:.2f} Q{x:.2f},{y:.2f} {x + 1.2:.2f},{y:.2f} H{x + w - 1.2:.2f} '
           f'Q{x + w:.2f},{y:.2f} {x + w:.2f},{y + 1.2:.2f} V{y + BAND:.2f} Z" fill="{GRAPH}"/>')
    _text(self, x + w / 2, y + 3.75, title, 2.0, CREAM, 800, "middle", 0.6)


g.Panel.text, g.Panel.ring, g.Panel.knob, g.Panel.button = text, ring, knob, button
g.Panel.field, g.Panel.jack, g.Panel.tray, g.Panel.section = field, jack, tray, section


def stand_ins(p):
    s = ['<defs><radialGradient id="jk" cx="0.4" cy="0.35" r="0.75"><stop offset="0" stop-color="#ffffff"/>'
         '<stop offset="0.6" stop-color="#c9cbd1"/><stop offset="1" stop-color="#8d9098"/></radialGradient></defs>']
    for kind, n, x, y, kw in p.comps:
        if kind in ("large", "knob", "small", "trim", "mini"):
            r = g.R[kind]
            s.append(f'<circle cx="{x}" cy="{y}" r="{r}" fill="#2f2e2c"/><circle cx="{x}" cy="{y}" r="{r - 0.3:.2f}" fill="#3a3937"/>'
                     f'<line x1="{x}" y1="{y - r * 0.3:.2f}" x2="{x}" y2="{y - r * 0.82:.2f}" stroke="#ece7da" stroke-width="{r * 0.15:.2f}" stroke-linecap="round"/>')
        elif kind in ("button", "lightbutton"):
            s.append(f'<rect x="{x - 4.4}" y="{y - 3.6}" width="8.8" height="7.2" rx="1" fill="#2a2928"/>'
                     f'<rect x="{x - 3.9}" y="{y - 3.1}" width="7.8" height="6.2" rx="0.8" fill="#b9b4a6"/>')
        elif kind in ("input", "output"):
            s.append(f'<circle cx="{x}" cy="{y}" r="3.15" fill="url(#jk)"/><circle cx="{x}" cy="{y}" r="2.35" fill="#e8e9ec"/><circle cx="{x}" cy="{y}" r="1.55" fill="#050505"/>')
    for sx in (7.62, p.W - 7.62):
        for sy in (2.54, g.H - 2.54):
            s.append(f'<circle cx="{sx}" cy="{sy}" r="1.6" fill="#b9b4a6" stroke="#77736a" stroke-width="0.25"/>')
    return s


g.stand_ins = stand_ins


def header(p, module, sub):
    """GENRA | MODULE / SUB as on the other CHOP modules (drawn over the name gpanel printed: spec name = 'GENRA')."""
    nw = g.width("GENRA", 5.1, 800, 1.08)
    bx = 12.9 + nw + 1.6
    p.e(f'<rect x="{bx:.2f}" y="2.6" width="0.9" height="6.0" rx="0.3" fill="{RED}"/>')
    _text(p, bx + 2.4, 5.3, module, 2.2, INK, 800, "start", 0.5)
    _text(p, bx + 2.4, 8.3, sub, 1.8, INK_DIM, 600, "start", 0.35)


if DARKLOOK:
    # GENRA CHOP's dark look: gpanel's own palette and sections (as SPLITTER, BEBEN dark); only the font rule
    import importlib
    importlib.reload(g)
    TEAL = "#2ec4b6"
    LCD_TXT, LCD_DIM = g.TXT, g.DIM
    JACKBAR = g.PLATE
    RED = "#ff4a4a"

    def dtext(self, x, y, s, size=1.8, color=None, weight=600, anchor="middle", sp=0.3, mock=False):
        _orig["text"](self, x, y, s, size if mock else max(size, 1.8), g.TXT if color is None else color, weight, anchor, sp, mock)

    def dknob(self, kind, name, x, y, label, dyn=None):
        self.add(kind, name, x, y)
        self.ring(x, y, g.R[kind], kind == "large")
        _orig["text"](self, x, y + g.R[kind] + 3.5, label, LBL, g.TXT, 700, "middle", 0.25)

    def dbutton(self, name, x, y, label, light=True):
        self.add("lightbutton" if light else "button", name, x, y)
        _orig["text"](self, x, y + g.R["button"] + 3.1, label, LBL, g.TXT, 700, "middle", 0.25)

    def djack(self, name, x, y, label, out_=False):
        self.add("output" if out_ else "input", name, x, y)
        if out_:
            self.e(f'<rect x="{x - 4.7:.2f}" y="{y - 4.2:.2f}" width="9.4" height="11.0" rx="0.9" fill="{g.mix(self.acc, g.PLATE, 0.32)}"/>')
        _orig["text"](self, x, y + 5.8, label, LBL, g.TXT if out_ else g.DIM, 700, "middle", 0.15)

    g.Panel.text, g.Panel.knob, g.Panel.button, g.Panel.jack = dtext, dknob, dbutton, djack

    def header(p, module, sub):
        _orig["text"](p, 4.0 + 0 * 0, 0, "", 1.8)  # (nothing: gpanel printed the name)
        nw = g.width(module, 5.1, 800, 1.08)
        bx = 12.9 + nw + 1.6
        p.e(f'<rect x="{bx:.2f}" y="2.6" width="0.9" height="6.0" rx="0.3" fill="{RED}"/>')
        _orig["text"](p, bx + 2.4, 5.3, "GENRA CHOP", 2.0, g.TXT, 800, "start", 0.5)
        _orig["text"](p, bx + 2.4, 8.3, sub, 1.8, g.DIM, 600, "start", 0.35)
