#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Mock frames of Shuttle's screen for judging layouts before building them (the v2 screen,
docs/design/2026-12-02-screen-v2-design.md). A frame is 240x320 like the panel, drawn in the
panel's own font (hako/sdk/font15.h, X11 misc-fixed 6x13) and colours (app/screen.h), from one
scene (the same song, tracks and REC in every mock) and a set of layout options; written 3x
for looking at on a phone or a desktop.

    python3 tools/uimock.py OUTDIR            # the first round's pairs and spec.json

Not the real drawing code: a sketch to compare variants side by side. What wins is then built
in app/screen.h and checked on the unit (PRINCIPLES §1)."""
import gzip, json, math, os, re, sys, tempfile
from PIL import Image, ImageDraw, ImageFont, PcfFontFile

HERE = os.path.dirname(os.path.abspath(__file__))
W, H, SCALE = 240, 320, 3

C = dict(bg=(0, 0, 0), bar=(27, 33, 48), cell=(18, 23, 34), line=(42, 50, 68), dim=(58, 67, 88),
         muted=(126, 138, 163), text=(233, 237, 243), amber=(243, 195, 74), cyan=(99, 208, 230),
         red=(255, 59, 48), green=(76, 217, 100), blue=(64, 128, 255), half=(160, 110, 245),
         half_dim=(72, 52, 124), bar_ok=(18, 72, 42), bar_near=(214, 110, 0), load_fill=(52, 168, 88))


def load_font15():
    src = open(os.path.join(HERE, "..", "hako", "sdk", "font15.h")).read()
    rows = re.findall(r"\{\s*((?:0x[0-9A-Fa-f]{4},?\s*){6})\}", src)
    return [[int(v, 16) for v in re.findall(r"0x[0-9A-Fa-f]{4}", r)] for r in rows[:95]]


F15 = load_font15()


def load_small(name="5x8"):
    """An X11 misc-fixed font (public domain) as a PIL font, for the denser variants."""
    path = "/usr/share/fonts/X11/misc/%s-ISO8859-1.pcf.gz" % name
    if not os.path.exists(path):
        return None
    with gzip.open(path) as fp:
        pf = PcfFontFile.PcfFontFile(fp)
        pf.compile()
        base = os.path.join(tempfile.mkdtemp(), name)
        pf.save(base)
    return ImageFont.load(base + ".pil")


FONTS = {"5x8": (load_small("5x8"), 5), "6x10": (load_small("6x10"), 6)}
SMALL = FONTS["5x8"][0]


class Frame:
    def __init__(self):
        self.im = Image.new("RGB", (W, H), C["bg"])
        self.d = ImageDraw.Draw(self.im)

    def rect(self, x, y, w, h, col):
        if w > 0 and h > 0:
            self.d.rectangle([x, y, x + w - 1, y + h - 1], fill=C.get(col, col) if isinstance(col, str) else col)

    def text(self, x, y, s, col, small=False):
        """small: False (the panel's 6x13), True (5x8), or a font's name ("5x8", "6x10")"""
        col = C[col] if isinstance(col, str) else col
        if small:
            font, adv = FONTS["5x8" if small is True else small]
            self.d.text((x, y), s, font=font, fill=col)
            return x + adv * len(s)
        for ch in s:
            g = F15[(ord(ch) - 32) if 32 <= ord(ch) < 127 else 31]
            for c in range(6):
                for r in range(15):
                    if g[c] >> r & 1 and 0 <= x + c < W and 0 <= y + r < H:
                        self.im.putpixel((x + c, y + r), col)
            x += 7
        return x

    def width(self, s, small=False):
        return (FONTS["5x8" if small is True else small][1] if small else 7) * len(s)

    def text_r(self, xr, y, s, col, small=False):
        self.text(xr - self.width(s, small), y, s, col, small)

    def text_c(self, xc, y, s, col, small=False):
        self.text(xc - self.width(s, small) // 2, y, s, col, small)

    def disc(self, cx, cy, r, col):
        self.d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=C[col])

    def arc(self, cx, cy, r, frac, col, back):
        for a0, a1, cc in ((135, 405, back), (135, 135 + 270 * frac, col)):
            self.d.arc([cx - r, cy - r, cx + r, cy + r], a0, a1, fill=C[cc], width=3)

    def save(self, path):
        self.im.resize((W * SCALE, H * SCALE), Image.NEAREST).save(path)


# The scene every mock shows: a set list loaded (song 3 of 8, Faded Wire next), T2 focused and
# dubbing on seq2 into fm, T3 muted, T4 held by the latch, T5 empty; state 2 of T2's three; scene
# 2 of four; C Ionian, half select on; fm's VOICE page 2 of 3 ("env").
SCENE = dict(song="CyPh", dirty=True, setpos="3/8", nxt="FaWi", bpm="120.0", pos="12.3", run=True,
             bat="B3", octave="+1/0", track=2, rec="dub", rec_big=True,
             chain=["seq2", "fm", "delay", "reverb", "mix"], focus=1, stage="VOICE", module="fm",
             licence="MIT", page="env", pages=3, page_no=1, page_names=["osc", "env", "mod"],
             knobs=[("attack", "12", "ms", .2), ("decay", "340", "ms", .55), ("sustain", "70", "%", .7), ("release", "1.2", "s", .45)],
             status="T2 DUBBING | REC: end", key="C Ion", half=True,
             sounding=[1, 1, 0, 1, 0], muted=[0, 0, 1, 0, 0], latched=[0, 0, 0, 1, 0], used=[1, 1, 1, 1, 0],
             st_used=[1, 1, 1, 0, 0], st_on=2, sc_used=[1, 1, 1, 1, 0], sc_on=2, cpu=62, cpu_peak=78, level=.7, peak=.82,
             levels=[.55, .8, .6, .45, 0], states=[1, 2, 1, 3, 0])

V2 = dict(top=16, chain_h=22, header=16, knobs=64, status=16, bottom=16, dashes="above", strips=True,
          half_style="bar", latch_mark="dot", groups="letters", small_labels=False, cpu_in_top=False)
# round 1's winners (the owner, 2026-12-02): letters (small, coloured perhaps), the whole bar violet,
# dashes above the knobs, knobs 64, side strips, the latch as a cyan edge; the font still open
V2R2 = dict(V2, latch_mark="edge", small_labels="6x10", letter_font="5x8", letter_colour="group",
            bottom_rows=1, top_order="song", clock="icon")


def clock_icon(f, x, y, kind, style):
    """the clock's source: a little clock and I (internal), E (external), or crossed (lost)"""
    if style == "text":
        return f.text(x, y + 4, {"int": "INT", "ext": "EXT", "lost": "LOST"}[kind], "text", small=True)
    f.d.ellipse([x, y + 3, x + 8, y + 11], outline=C["text"])
    f.rect(x + 4, y + 5, 1, 3, "text"), f.rect(x + 4, y + 7, 2, 1, "text")
    if kind == "lost":
        f.d.line([(x, y + 12), (x + 9, y + 2)], fill=C["red"], width=2)
        return x + 11
    return f.text(x + 10, y + 4, "I" if kind == "int" else "E", "text", small=True)


def top_r2(f, s, o):
    """the top bar: the song and the transport (REC, PLAY's state, the clock)"""
    h = o["top"]
    f.rect(0, 0, W, h, "bar_ok")
    f.rect(0, h - 1, W, 1, "bg")
    col = "blue" if s["rec"] == "dub" else "red"
    if s["rec_big"]:
        f.disc(7, 7, 6, "text"), f.disc(7, 7, 5, col)
    else:
        f.disc(7, 7, 2, col)
    song = s["song"] + ("*" if s["dirty"] else " ")
    setp = "%s>%s" % (s["setpos"], s["nxt"])
    run = (">" if s["run"] else "#") + s["pos"]
    if o["top_order"] == "song":           # REC, the song, the set ... the clock, tempo, transport
        x = f.text(16, 0, song, "text")
        f.text(x + 4, 1 if o["small_labels"] else 0, setp, "text", small=o["small_labels"])
        x = clock_icon(f, 136, 0, s.get("clock", "int"), o["clock"])
        f.text(x + 3, 0, s["bpm"], "text")
        f.text_r(W - 10, 0, run, "text")
    else:                                   # REC, transport, tempo, the clock ... the song, the set
        x = f.text(16, 0, run, "text")
        x = f.text(x + 4, 0, s["bpm"], "text")
        x = clock_icon(f, x + 3, 0, s.get("clock", "int"), o["clock"])
        f.text_r(W - 10, 1 if o["small_labels"] else 0, setp, "text", small=o["small_labels"])
        f.text_r(W - 14 - f.width(setp, o["small_labels"]), 0, song, "text")
    f.rect(W - 7, 4, 5, 9, "muted"), f.rect(W - 6, 5, 3, 3, "bar_ok")    # battery: three quarters


def top_v2(f, s, o):
    h = o["top"]
    f.rect(0, 0, W, h, "bar_ok")                 # the load's colour, as today (the owner, 2026-12-02)
    f.rect(0, h - 1, W, 1, "bg")
    big = s["rec_big"]
    col = "blue" if s["rec"] == "dub" else "red"
    if big:
        f.disc(7, 7, 6, "text"), f.disc(7, 7, 5, col)
    else:
        f.disc(7, 7, 2, col)
    x = f.text(16, 0, s["song"] + ("*" if s["dirty"] else " "), "text")
    f.text(56, 0, "%s>%s" % (s["setpos"], s["nxt"]), "text", small=o["small_labels"])
    f.text(116, 0, s["octave"], "text")
    if o["cpu_in_top"]:
        f.text_r(238, 0, "%u%%" % s["cpu"], "text")
        f.text(150, 0, s["bpm"][:3], "text")
        f.text(174, 0, (">" if s["run"] else "#") + s["pos"], "text")
    else:
        f.text(148, 0, s["bpm"], "text")
        f.text(186, 0, (">" if s["run"] else "#") + s["pos"], "text")
        f.text_r(240, 0, s["bat"], "muted")


def chain(f, s, y, h):
    w = W // 5
    for i, name in enumerate(s["chain"]):
        foc = i == s["focus"]
        f.rect(i * w + 1, y + 1, w - 2, h - 2, "amber" if foc else "cell")
        f.text_c(i * w + w // 2, y + (h - 15) // 2, name[:6], "bg" if foc else "text")


def header_v2(f, s, y, h, o):
    f.text(4, y, s["stage"], "muted")
    f.text(4 + f.width(s["stage"]) + 7, y, s["module"], "text")
    f.text_r(236, y, "%s  %s" % (s["page"], s["licence"]), "muted")


def body(f, s, x0, y0, x1, y1):
    """fm's envelope page: the shape and where a held note is in it, scaled to the room"""
    h, w = y1 - y0, x1 - x0
    f.rect(x0, y0, w, h, "bg")
    bx0, by0, bx1, by1 = x0 + 10, y0 + 8, x1 - 10, y1 - 22
    pts = [(0, 1), (.12, 0), (.42, .3), (.75, .3), (1, 1)]
    xy = [(bx0 + px * (bx1 - bx0), by0 + py * (by1 - by0)) for px, py in pts]
    f.d.line([(bx0, by1), (bx1, by1)], fill=C["line"])
    f.d.line(xy, fill=C["amber"], width=2)
    f.disc(int(xy[2][0] + 20), int(xy[2][1]), 3, "text")
    f.text(bx0, y1 - 17, "voices 3/4  held 2", "muted")


def side_strips(f, s, y0, y1):
    h = y1 - y0
    lv = int(h * s["level"])
    f.rect(0, y0, 3, h, "cell")
    f.rect(0, y1 - lv, 3, lv, "green")
    f.rect(0, y1 - int(h * s["peak"]), 3, 1, "text")
    cp = int(h * s["cpu"] / 100)
    f.rect(W - 3, y0, 3, h, "cell")
    f.rect(W - 3, y1 - cp, 3, cp, "bar_near" if s["cpu"] >= 65 else "green")
    f.rect(W - 3, y1 - int(h * s["cpu_peak"] / 100), 3, 1, "text")    # the high-water mark


def status(f, s, y, h):
    f.rect(0, y, W, h, "bar")
    f.text(4, y + (h - 15) // 2, s["status"], "cyan")


def dashes(f, s, y):
    n, dw, gap = s["pages"], 22, 4
    x = W // 2 - (n * dw + (n - 1) * gap) // 2
    for i in range(n):
        f.rect(x + i * (dw + gap), y, dw, 2, "text" if i == s["page_no"] else "dim")


def knobs(f, s, y, h, small, tight=False):
    stub, cw = 10, (W - 10) // 4
    f.rect(0, y, stub - 2, h, "cell")
    for i, (name, val, unit, frac) in enumerate(s["knobs"]):
        x = stub + i * cw
        f.rect(x + 1, y, cw - 2, h, "cell")
        f.text_c(x + cw // 2, y + 1, name[:8], "muted", small=small)
        r = max(12, min(19, (h - 28) // 2))    # (today's rings: about 19 px)
        cy = y + 16 + r + (1 if h > 70 else 0)
        if tight:                              # round 3: no empty space under the ring
            r, cy = 18, y + 12 + 18
        f.arc(x + cw // 2, cy, r, frac, "amber", "dim")
        f.text_c(x + cw // 2, cy - (6 if small else 10), val, "text", small=small)
        f.text_c(x + cw // 2, cy + (2 if small else 4), unit, "muted", small=True)
        if h >= 76:
            f.text_c(x + cw // 2, y + h - 12, str(i + 1), "dim", small=True)


def bottom_v2(f, s, y, o):
    h = o["bottom"]
    half = s["half"]
    f.rect(0, y, W, h, "half" if half and o["half_style"] == "bar" else "bar")
    lab_w = 40
    if half and o["half_style"] == "label":
        f.rect(0, y, lab_w, h, "half")
        f.rect(0, y, W, 2, "half")
    on_violet = half and o["half_style"] == "bar"
    f.text(3, y + (h - 15) // 2, s["key"], "bg" if half else "muted")
    x = lab_w + 4
    letters = o["groups"] == "letters"
    cw = 9 if letters else 11
    groups = [("T", s["sounding"], None, "amber"), ("st", s["st_used"], s["st_on"], "green"), ("sc", s["sc_used"], s["sc_on"], "cyan")]
    for g, (name, bits, on, col) in enumerate(groups):
        if letters:
            x = f.text(x, y + 1, name, "bg" if on_violet else "muted") + 1
        elif g:
            f.rect(x, y + 3, 1, h - 6, "bg" if on_violet else "dim")
            x += 4
        for i in range(5):
            lit = bits[i] if g == 0 else (i + 1 == on)
            used = s["used"][i] if g == 0 else bits[i]
            f.rect(x, y, cw - 1, h, C[col] if lit else ("half_dim" if on_violet else "bg"))
            f.text(x + (cw - 7) // 2 + 1, y + (h - 15) // 2, str(i + 1),
                   "bg" if lit else ("text" if used else "dim"))
            if g == 0 and s["muted"][i]:
                f.rect(x, y + h // 2, cw - 1, 1, "red")
            if g == 0 and i + 1 == s["track"]:
                f.rect(x, y + h - 2, cw - 1, 2, "text")
            if g == 0 and s["latched"][i]:
                if o["latch_mark"] == "dot":
                    f.rect(x + cw - 4, y + 1, 2, 2, "cyan" if not lit else "bg")
                else:
                    f.rect(x, y, cw - 1, 2, "cyan")
            x += cw
        x += 6


def bottom_r2(f, s, y, o):
    """the keyboard: left the white keys (key, scale, octave/transpose), right the black keys
    (tracks, the focused track's states, scenes); violet when half select is on"""
    h = o["bottom"]
    half = s["half"]
    f.rect(0, y, W, h, "half" if half else "bar")
    ink_off = "half_dim" if half else "bg"
    lab = "%s %s" % (s["key"], s["octave"])
    two = o["bottom_rows"] == 2
    lf = o["letter_font"]
    if two:                                 # a thin row each: the white keys over the black keys
        f.text(3, y + 1, lab, "bg" if half else "muted", small="6x10")
        f.text_r(W - 3, y + 1, "half" if half else "full", "bg" if half else "muted", small="6x10")
        ry, rh, x = y + 12, h - 12, 3
    else:
        x = f.text(3, y + (h - 15) // 2, lab, "bg" if half else "muted") + 4
        ry, rh = y, h
    groups = [("T", s["sounding"], None, "amber"), ("st", s["st_used"], s["st_on"], "green"),
              ("sc", s["sc_used"], s["sc_on"], "cyan")]
    cw = 10 if two else 8                  # (one row: key and octave take 74 px, so 8 px cells)
    for g, (name, bits, on, col) in enumerate(groups):
        lc = col if o["letter_colour"] == "group" else ("bg" if half else "muted")
        if o["letter_colour"] == "group" and half:
            lc = "bg"
        x = f.text(x, ry + (rh - 8) // 2, name, lc, small=lf) + 1
        for i in range(5):
            lit = bits[i] if g == 0 else (i + 1 == on)
            used = s["used"][i] if g == 0 else bits[i]
            f.rect(x, ry, cw - 1, rh, C[col] if lit else ink_off)
            if rh >= 14:
                f.text(x + (cw - 7) // 2 + (1 if cw > 8 else 0), ry + (rh - 15) // 2, str(i + 1), "bg" if lit else ("text" if used else "dim"))
            else:
                f.text(x + (cw - 6) // 2, ry + (rh - 10) // 2, str(i + 1), "bg" if lit else ("text" if used else "dim"), small="6x10")
            if g == 0 and s["muted"][i]:
                f.rect(x, ry + rh // 2, cw - 1, 1, "red")
            if g == 0 and i + 1 == s["track"]:
                f.rect(x, ry + rh - 2, cw - 1, 2, "text")
            if g == 0 and s["latched"][i]:
                f.rect(x, ry, cw - 1, 2, "cyan")
            x += cw
        x += 4


def frame_r2(s, o):
    f = Frame()
    top_r2(f, s, o)
    y = o["top"]
    chain(f, s, y, o["chain_h"])
    y += o["chain_h"]
    header_v2(f, s, y, o["header"], o)
    y += o["header"]
    bottom_y = H - o["bottom"]
    knob_y = bottom_y - 2 - o["knobs"]
    dash_y = knob_y - 3
    status_y = dash_y - 1 - o["status"]
    body(f, s, 4, y, W - 4, status_y)
    side_strips(f, s, y, status_y)
    status(f, s, status_y, o["status"])
    dashes(f, s, dash_y)
    knobs(f, s, knob_y, o["knobs"], o["small_labels"])
    bottom_r2(f, s, bottom_y, o)
    return f


def top_r3(f, s, o):
    """round 2's verdict: the song and set on the left; REC by the transport on the right, PLAY's
    state as an icon, the clock's letter left of its icon"""
    h = o["top"]
    f.rect(0, 0, W, h, "bar_ok")
    f.rect(0, h - 1, W, 1, "bg")
    x = f.text(2, 0, s["song"] + ("*" if s["dirty"] else " "), "text")
    f.text(x + 3, 2, "%s>%s" % (s["setpos"], s["nxt"]), "text", small="6x10")
    col = "blue" if s["rec"] == "dub" else "red"
    cx = 128
    if s["rec_big"]:
        f.disc(cx, 7, 6, "text"), f.disc(cx, 7, 5, col)
    else:
        f.disc(cx, 7, 2, col)
    if s["run"]:                            # PLAY's state: a triangle playing, a square stopped
        f.d.polygon([(138, 3), (138, 11), (144, 7)], fill=C["text"])
    else:
        f.rect(138, 4, 7, 7, "text")
    x = f.text(147, 0, s["pos"], "text")
    x = f.text(x + 3, 0, s["bpm"], "text")
    kind = s.get("clock", "int")
    if kind == "lost":
        clock_icon(f, x + 3, 0, kind, "icon")
    else:
        x2 = f.text(x + 3, 2, "I" if kind == "int" else "E", "text", small="6x10")
        f.d.ellipse([x2, 3, x2 + 8, 11], outline=C["text"])
        f.rect(x2 + 4, 5, 1, 3, "text"), f.rect(x2 + 4, 7, 2, 1, "text")
    f.rect(W - 6, 4, 5, 9, "muted"), f.rect(W - 5, 5, 3, 3, "bar_ok")


def track_strip(f, s, y, h, style):
    """the tracks at the top (the owner, 2026-12-02): a column a track under the top bar, its
    level now, its mute and focus (and with "full" its number and state)"""
    cw = W // 5
    for t in range(5):
        x = t * cw
        foc = t + 1 == s["track"]
        f.rect(x, y, cw - 1, h, "line" if foc else "cell")
        empty = not s["used"][t]
        lv = s["levels"][t] if not s["muted"][t] else 0
        if style == "full":
            f.text(x + 2, y + (h - 10) // 2, "T%u" % (t + 1), "text" if foc else ("dim" if empty else "muted"), small="6x10")
            f.text_r(x + cw - 3, y + (h - 10) // 2, ("S%u" % s["states"][t]) if s["states"][t] else "", "muted", small="6x10")
            mx, mw = x + 16, cw - 34
        else:
            mx, mw = x + 3, cw - 7
        f.rect(mx, y + h // 2 - 1, mw, 3, "bg")
        if s["muted"][t]:
            f.rect(mx, y + h // 2, mw, 1, "red")          # muted: a red line where its level would be
        else:
            f.rect(mx, y + h // 2 - 1, int(mw * lv), 3, "green" if lv < .75 else "amber")
        if foc and style == "meter2":            # round 3: the focus must read at a glance
            f.d.rectangle([x, y, x + cw - 2, y + h - 1], outline=C["text"])
        elif foc:
            f.rect(x, y + h - 1, cw - 1, 1, "text")
        if s["latched"][t]:
            f.rect(x, y, cw - 1, 1, "cyan")


def frame_r3(s, o):
    f = Frame()
    top_r3(f, s, o)
    y = o["top"]
    if o["strip"]:
        track_strip(f, s, y, o["strip_h"], o["strip"])
        y += o["strip_h"] + 1
    chain(f, s, y, o["chain_h"])
    y += o["chain_h"]
    header_v2(f, s, y, o["header"], o)
    y += o["header"]
    bottom_y = H - o["bottom"]
    knob_y = bottom_y - 2 - o["knobs"]
    dash_y = knob_y - 3
    status_y = dash_y - 1 - o["status"]
    body(f, s, 4, y, W - 4, status_y)
    side_strips(f, s, y, status_y)
    status(f, s, status_y, o["status"])
    dashes(f, s, dash_y)
    knobs(f, s, knob_y, o["knobs"], o["small_labels"], o.get("tight_knobs", False))
    bottom_r3(f, s, bottom_y, o)
    return f


def bottom_r3(f, s, y, o):
    """one row (round 2): the letters in 6x10 and their colours, on dark chips when violet"""
    h = o["bottom"]
    half = s["half"]
    f.rect(0, y, W, h, "half" if half else "bar")
    ink_off = "half_dim" if half else "bg"
    x = f.text(3, y + (h - 15) // 2, "%s %s" % (s["key"], s["octave"]), "bg" if half else "muted") + 3
    groups = [("M" if o.get("mutes_only") else "T", s["sounding"], None, "amber"), ("st", s["st_used"], s["st_on"], "green"),
              ("sc", s["sc_used"], s["sc_on"], "cyan")]
    for g, (name, bits, on, col) in enumerate(groups):
        lw = f.width(name, "6x10") + 2
        f.rect(x, y + 2, lw, h - 4, "bar")          # its dark chip (on the dark bar it melts in)
        f.text(x + 1, y + (h - 10) // 2, name, col, small="6x10")
        x += lw + 1
        for i in range(5):
            lit = bits[i] if g == 0 else (i + 1 == on)
            used = s["used"][i] if g == 0 else bits[i]
            if g == 0 and o.get("mutes_only"):   # M: lit red when muted, nothing else
                f.rect(x, y, 7, h, C["red"] if s["muted"][i] else ink_off)
                f.text(x, y + (h - 15) // 2, str(i + 1), "bg" if s["muted"][i] else ("text" if used else "dim"))
                x += 8
                continue
            f.rect(x, y, 7, h, C[col] if lit else ink_off)
            f.text(x, y + (h - 15) // 2, str(i + 1), "bg" if lit else ("text" if used else "dim"))
            if g == 0 and s["muted"][i]:
                f.rect(x, y + h // 2, 7, 1, "red")
            if g == 0 and i + 1 == s["track"]:
                f.rect(x, y + h - 2, 7, 2, "text")
            if g == 0 and s["latched"][i]:
                f.rect(x, y, 7, 2, "cyan")
            x += 8
        x += 3


V2R3 = dict(V2R2, strip=None, strip_h=10)
# round 3's verdicts: the meters strip at the top (7 px) with the focus plain; the bottom's
# tracks become M, mutes only (what the black keys do there); new top bar; chips kept
V2R4 = dict(V2R3, strip="meter2", strip_h=7, mutes_only=True, knobs=50, tight_knobs=True, sides="caps")


def round3(out):
    os.makedirs(out, exist_ok=True)
    s = SCENE
    pairs = []

    def pair(name, fa, fb, la, lb, q):
        fa.save(os.path.join(out, name + "_a.png")), fb.save(os.path.join(out, name + "_b.png"))
        pairs.append(dict(a=name + "_a.png", b=name + "_b.png", a_label=la, b_label=lb, question=q))

    r3 = lambda sc=s, **k: frame_r3(sc, dict(V2R3, **k))
    pair("strip", r3(), r3(strip="full", strip_h=12), "no track strip", "track strip",
         "A track strip under the top bar (each track: number, level now, state; focused one lit, T3 muted, "
         "T4 latched), or none (the bottom bar's T cells only)?")
    pair("strip_style", r3(strip="full", strip_h=12), r3(strip="meter", strip_h=7), "numbers, 12 px", "meters only, 7 px",
         "The track strip with numbers and states (12 px), or only the level meters (7 px)?")
    pair("chips", r3(sc=dict(s, half=True)), r3(sc=dict(s, half=False)), "half (violet)", "full",
         "Not a contest, a check: the letters on dark chips, half select on (violet) and off. Readable on both? "
         "Score = if both work.")
    pair("top", r3(), frame_r2(s, dict(V2R2, top_order="song")), "new top", "round 2's top",
         "The new top bar (song and set left; REC, PLAY's icon, position, tempo and the clock with its "
         "letter on the right) against round 2's?")
    pair("stopped", r3(sc=dict(s, run=False, rec_big=False, rec="rep")), r3(sc=dict(s, clock="lost")),
         "stopped, replace next", "clock lost",
         "Not a contest, a check of the top bar's states: stopped with a replace set (small red circle, the "
         "square), and playing with the clock lost (crossed). Score = if both read well.")
    spec = dict(title="Shuttle screen v2, round 3",
                brief="Round 2's verdicts are in: the bottom bar one row with its letters in 6x10 on dark "
                      "chips, labels in 6x10, the new top bar. New: a track strip at the top (levels, mute, "
                      "focus). Two pairs are checks, not contests: say '=' if both read well, and note what doesn't.",
                columns=["rather have", "note"], pairs=pairs)
    json.dump(spec, open(os.path.join(out, "spec.json"), "w"), indent=1)
    return spec


def page_row(f, s, y, h):
    """the review (2026-12-02): the header row goes; the pages are named here, the shown one lit,
    above the knobs where the dashes were; a module's status word at the right"""
    names = s.get("page_names") or [str(i + 1) for i in range(s["pages"])]
    x = 4
    for i, n in enumerate(names):
        on = i == s["page_no"]
        w = f.width(n, "6x10") + 6
        f.rect(x, y, w, h, "line" if on else "bg")
        if on:
            f.rect(x, y + h - 1, w, 1, "text")
        f.text(x + 3, y, n, "text" if on else "dim", small="6x10")
        x += w + 2
    if s.get("mstatus"):
        f.text_r(W - 4, y, s["mstatus"], "cyan", small="6x10")


def message_band(f, s, y0, y1):
    """messages over the body's foot while they last (no row of their own)"""
    m = s.get("msg")
    if not m:
        return
    alert = m.startswith("!")
    f.rect(0, y1 - 16, W, 16, "amber" if alert else "bar")
    f.text(4, y1 - 15, m.lstrip("!"), "bg" if alert else "cyan")


def side_strips_v2(f, s, y0, y1, caps):
    """the fine tuning (2026-12-02): the left strip is the master (the set's output), stereo, an
    audio meter's colours; the right is the CPU, one bar in blocks in the top bar's load colours
    with ticks at 50 and 75 %; caps: a letter over each (M, %)"""
    if caps:
        f.text(0, y0, "M", "muted", small="5x8")
        f.text(W - 5, y0, "%", "muted", small="5x8")
        y0 += 9
    h = y1 - y0
    for k, lv in enumerate((s["level"], s.get("level_r", s["level"] - .08))):
        x = k * 3
        f.rect(x, y0, 2, h, "cell")
        n = int(h * lv)
        for yy in range(y1 - n, y1):                # green, amber over -6 dB, red over -1 dB
            fr = (y1 - yy) / h
            f.rect(x, yy, 2, 1, "red" if fr > .92 else "amber" if fr > .75 else "green")
        f.rect(x, y1 - int(h * min(1, lv + .1)), 2, 1, "text")     # the peak held
    cpu = s["cpu"]
    f.rect(W - 5, y0, 5, h, "bar_ok")
    filled = int(h * cpu / 100)
    for yy in range(y1 - filled, y1, 4):            # blocks of 3, a gap of 1
        f.rect(W - 4, yy, 3, min(3, y1 - yy), "bar_near" if cpu >= 65 else "load_fill")
    for t in (.5, .75):
        f.rect(W - 5, y1 - int(h * t), 1, 1, "text")
    f.rect(W - 5, y1 - int(h * s["cpu_peak"] / 100), 5, 1, "text")


def frame_r5(s, o):
    f = Frame()
    top_r3(f, s, o)
    y = o["top"]
    track_strip(f, s, y, o["strip_h"], "meter2")
    y += o["strip_h"] + 1
    chain(f, s, y, o["chain_h"])
    y += o["chain_h"]
    bottom_y = H - o["bottom"]
    knob_y = bottom_y - 2 - o["knobs"]
    page_y = knob_y - 11
    body(f, s, 4, y, W - 4, page_y - 1)
    if o.get("sides", "plain") == "plain":
        side_strips(f, s, y, page_y - 1)
    else:
        f.rect(0, y, 7, page_y - 1 - y, "bg"), f.rect(W - 7, y, 7, page_y - 1 - y, "bg")
        side_strips_v2(f, s, y, page_y - 1, o["sides"] == "caps")
    message_band(f, s, y, page_y - 1)
    page_row(f, s, page_y, 10)
    knobs(f, s, knob_y, o["knobs"], o["small_labels"], True)
    bottom_r3(f, s, bottom_y, o)
    return f


V2R5 = None


def round4(out):
    os.makedirs(out, exist_ok=True)
    s = SCENE
    pairs = []

    def pair(name, fa, fb, la, lb, q):
        fa.save(os.path.join(out, name + "_a.png")), fb.save(os.path.join(out, name + "_b.png"))
        pairs.append(dict(a=name + "_a.png", b=name + "_b.png", a_label=la, b_label=lb, question=q))

    r5 = lambda sc=s, **k: frame_r5(sc, dict(V2R4, **k))
    pair("sides", r5(), r5(sides="shape"), "plain strips", "shaped strips",
         "The body's two side strips. Left is the master's level (the set's output; each track's is in "
         "the strip at the top), right the CPU. Plain (two thin bars alike), or shaped (the master a "
         "stereo pair in a meter's green, amber, red; the CPU one bar in blocks, in the top bar's load "
         "colours, ticks at 50 and 75 %)? Which tells them apart at a glance?")
    pair("caps", r5(sides="shape"), r5(sides="caps"), "shaped", "shaped + letters",
         "Shaped strips alone, or with a small letter over each (M the master, % the CPU)?")
    hot = dict(s, cpu=82, cpu_peak=91, level=.97, level_r=.9)
    pair("hot", r5(sc=hot, sides="shape"), r5(sc=hot, sides="caps"), "shaped, busy", "letters, busy",
         "A check, not a contest: a busy, loud moment (CPU 82 %, the master near clipping). Do both "
         "strips still read as what they are? Score '=' if both work; note what doesn't.")
    spec = dict(title="Shuttle screen v2, round 4: the side strips",
                brief="Fine tuning: telling the CPU strip from the level strip, and saying the level is the "
                      "master's (the tracks' levels are in the strip at the top).",
                columns=["rather have", "note"], pairs=pairs)
    json.dump(spec, open(os.path.join(out, "spec.json"), "w"), indent=1)


def current(out):
    """the baseline so far, in a few states, for the browse page (not a blind round)"""
    os.makedirs(out, exist_ok=True)
    s = SCENE
    for name, sc in (("1-playing-dub", s), ("2-half-off", dict(s, half=False)),
                     ("3-stopped-replace", dict(s, run=False, rec_big=False, rec="rep")),
                     ("4-clock-lost-T1", dict(s, clock="lost", track=1))):
        frame_r5(sc, V2R4).save(os.path.join(out, "v2-%s.png" % name))
    frame_r5(dict(s, msg="FaWi unsaved: OK new, NO keep"), V2R4).save(os.path.join(out, "v2-5-message.png"))
    frame_r5(dict(s, msg="!T2 REC: last bar, 3 2 1"), V2R4).save(os.path.join(out, "v2-6-alert.png"))


def round2(out):
    os.makedirs(out, exist_ok=True)
    s = SCENE
    pairs = []

    def pair(name, fa, fb, la, lb, q):
        fa.save(os.path.join(out, name + "_a.png")), fb.save(os.path.join(out, name + "_b.png"))
        pairs.append(dict(a=name + "_a.png", b=name + "_b.png", a_label=la, b_label=lb, question=q))

    r2 = lambda **k: frame_r2(s, dict(V2R2, **k))
    pair("rows", r2(), r2(bottom_rows=2, bottom=24), "one row", "two rows",
         "The bottom bar (the keyboard): one dense row (key and octave beside the groups), or two thin rows "
         "(white keys above: key, octave, full/half; black keys below)?")
    pair("order", r2(top_order="song"), r2(top_order="transport"), "song first", "transport first",
         "The top bar's order: the song and set on the left and the clock and transport on the right, or "
         "the transport by REC's circle and the song on the right?")
    pair("letters", r2(letter_colour="group"), r2(letter_colour="muted"), "letters coloured", "letters grey",
         "T, st and sc in their group's colour (amber, green, cyan), or grey? (On violet both are dark.)")
    pair("letters_off", frame_r2(dict(s, half=False), dict(V2R2, letter_colour="group")),
         frame_r2(dict(s, half=False), dict(V2R2, letter_colour="muted")), "coloured, full", "grey, full",
         "The same with half select off (the bar not violet): coloured or grey letters?")
    pair("font_mid", r2(small_labels="6x10"), r2(small_labels="5x8"), "6x10", "5x8",
         "Labels (knob names and units, the set position): the in-between 6x10 font, or the 5x8?")
    pair("font_big", r2(small_labels="6x10"), r2(small_labels=False), "6x10", "panel font",
         "Labels: the in-between 6x10 font, or the panel's own (6x13)?")
    pair("clock", r2(clock="icon"), r2(clock="text"), "icon", "text",
         "The clock's source (internal here): a little clock with I, or the word INT?")
    pair("clock_lost", frame_r2(dict(s, clock="lost"), dict(V2R2, clock="icon")),
         frame_r2(dict(s, clock="lost"), dict(V2R2, clock="text")), "icon crossed", "LOST",
         "The clock lost (an external clock stopped arriving): a crossed clock, or the word LOST?")
    spec = dict(title="Shuttle screen v2, round 2",
                brief="Round 1's winners are in every mock (letters, the whole bar violet, dashes above the "
                      "knobs, 64 px knobs, side strips, the latch as a cyan edge). The top bar is the song and "
                      "the transport; the bottom bar is the keyboard (white keys left, black keys right). Each "
                      "pair differs in one thing. On a phone the size is near the panel's; on a desktop, "
                      "lean back. The fonts can be tried on the unit later.",
                columns=["rather have", "note"], pairs=pairs)
    json.dump(spec, open(os.path.join(out, "spec.json"), "w"), indent=1)
    return spec


def frame_v2(s, o):
    f = Frame()
    top_v2(f, s, o)
    y = o["top"]
    chain(f, s, y, o["chain_h"])
    y += o["chain_h"]
    header_v2(f, s, y, o["header"], o)
    y += o["header"]
    bottom_y = H - o["bottom"]
    knob_y = bottom_y - 2 - o["knobs"] - (4 if o["dashes"] == "below" else 0)
    dash_y = knob_y - 3 if o["dashes"] == "above" else knob_y + o["knobs"] + 1
    status_y = (dash_y if o["dashes"] == "above" else knob_y) - 1 - o["status"]
    x0, x1 = (4, W - 4) if o["strips"] else (0, W)
    body(f, s, x0, y, x1, status_y)
    if o["strips"]:
        side_strips(f, s, y, status_y)
    status(f, s, status_y, o["status"])
    dashes(f, s, dash_y)
    knobs(f, s, knob_y, o["knobs"], o["small_labels"])
    bottom_v2(f, s, bottom_y, o)
    return f


def frame_v1(s):
    """Today's screen (2026-12-02), roughly: the title with LATCH and CPU, tall chain and header,
    the page dots where the strip goes, tall knobs"""
    f = Frame()
    f.rect(0, 0, W, 18, "bar_ok"), f.rect(0, 18, W, 3, "bar_ok"), f.rect(0, 19, W * s["cpu"] // 100, 2, "text")
    f.text(1, 1, "LAT", "text", small=True), f.text(1, 9, "4", "text", small=True)   # (the tiny LATCH block)
    col = "blue" if s["rec"] == "dub" else "red"
    f.disc(29, 9, 6, "text"), f.disc(29, 9, 5, col)
    f.text(38, 2, "T%u %s%s St%u Sc%u" % (s["track"], s["song"], "*" if s["dirty"] else "", s["st_on"], s["sc_on"]), "text")
    f.text_r(238, 2, ">%s %u%%" % (s["pos"], s["cpu"]), "text")
    chain(f, s, 24, 30)
    f.text(6, 62, s["stage"], "muted")
    f.text(6, 78, s["module"], "text"), f.text(7, 78, s["module"], "text")
    f.text_r(234, 62, s["licence"], "muted"), f.text_r(234, 80, s["page"], "muted")
    body(f, s, 0, 110, W, 204)
    status(f, s, 204, 16)
    if s["half"]:
        bottom_v2(f, s, 220, dict(V2, bottom=16, half_style="label", groups="letters", latch_mark="dot"))
    else:
        dashes(f, s, 228)
    knobs(f, s, 236, 84, False)
    return f


def round1(out):
    os.makedirs(out, exist_ok=True)
    s = SCENE
    pairs = []

    def pair(name, fa, fb, la, lb, q):
        fa.save(os.path.join(out, name + "_a.png")), fb.save(os.path.join(out, name + "_b.png"))
        pairs.append(dict(a=name + "_a.png", b=name + "_b.png", a_label=la, b_label=lb, question=q))

    v2 = lambda **k: frame_v2(s, dict(V2, **k))
    pair("overall", frame_v1(s), v2(), "today", "v2",
         "Today's screen against a first v2 (same song, same moment). Which would you rather glance at mid-set?")
    pair("half", v2(half_style="bar"), v2(half_style="label"), "whole bar violet", "label + edge violet",
         "Half select shown by the bottom bar: the whole bar violet, or the scale label and a top edge?")
    pair("latch", v2(latch_mark="dot"), v2(latch_mark="edge"), "dot", "edge",
         "T4 is held by the latch: a small dot in its cell, or a cyan edge along the cell's top?")
    pair("groups", v2(groups="letters"), v2(groups="dividers"), "T st sc letters", "dividers, wider cells",
         "The bottom bar's three groups (tracks, states, scenes): named by letters, or split by dividers with wider cells?")
    pair("dashes", v2(dashes="above"), v2(dashes="below"), "above the knobs", "below the knobs",
         "Which page of three (dashes): a line above the knobs, or below them over the bottom bar?")
    pair("strips", v2(strips=True), v2(strips=False, cpu_in_top=True), "side strips", "CPU % in the top bar",
         "Level and CPU as 3 px strips beside the body (CPU with a high-water tick), or CPU as a number in the top bar?")
    pair("knobs", v2(knobs=64), v2(knobs=76), "knobs 64 px", "knobs 76 px",
         "Knob row height: 64 px (more body) or 76 px (bigger rings)?")
    pair("small", v2(small_labels=False), v2(small_labels=True), "one font", "small font for labels",
         "Knob names and values (and the set position) in the panel's font, or a smaller 5x8 font for density?")
    spec = dict(title="Shuttle screen v2, round 1",
                brief="Mocks at the panel's size (240x320, shown 3x) in its font and colours; each pair "
                      "differs in one thing (the question says what). The scene: song 3 of a set of 8 (Faded "
                      "Wire next), T2 focused and dubbing (the large blue circle), T3 muted, T4 latched, "
                      "half select on, fm's envelope page 2 of 3. Pick what you'd rather have and say why in "
                      "the note; 'neither' and better ideas are welcome there.",
                columns=["rather have", "note"], pairs=pairs)
    json.dump(spec, open(os.path.join(out, "spec.json"), "w"), indent=1)
    return spec


if __name__ == "__main__":
    which = sys.argv[2] if len(sys.argv) > 2 else "1"
    dict(zip("1234c", (round1, round2, round3, round4, current)))[which](sys.argv[1] if len(sys.argv) > 1 else "work/uimock")
