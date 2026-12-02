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
         half_dim=(72, 52, 124), bar_ok=(18, 72, 42), bar_near=(214, 110, 0))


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


SMALL = load_small("5x8")


class Frame:
    def __init__(self):
        self.im = Image.new("RGB", (W, H), C["bg"])
        self.d = ImageDraw.Draw(self.im)

    def rect(self, x, y, w, h, col):
        if w > 0 and h > 0:
            self.d.rectangle([x, y, x + w - 1, y + h - 1], fill=C.get(col, col) if isinstance(col, str) else col)

    def text(self, x, y, s, col, small=False):
        col = C[col] if isinstance(col, str) else col
        if small and SMALL:
            self.d.text((x, y), s, font=SMALL, fill=col)
            return x + 5 * len(s)
        for ch in s:
            g = F15[(ord(ch) - 32) if 32 <= ord(ch) < 127 else 31]
            for c in range(6):
                for r in range(15):
                    if g[c] >> r & 1:
                        self.im.putpixel((x + c, y + r), col)
            x += 7
        return x

    def width(self, s, small=False):
        return (5 if small and SMALL else 7) * len(s)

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
             licence="MIT", page="env", pages=3, page_no=1,
             knobs=[("attack", "12", "ms", .2), ("decay", "340", "ms", .55), ("sustain", "70", "%", .7), ("release", "1.2", "s", .45)],
             status="T2 DUBBING | REC: end", key="C Ion", half=True,
             sounding=[1, 1, 0, 1, 0], muted=[0, 0, 1, 0, 0], latched=[0, 0, 0, 1, 0], used=[1, 1, 1, 1, 0],
             st_used=[1, 1, 1, 0, 0], st_on=2, sc_used=[1, 1, 1, 1, 0], sc_on=2, cpu=62, cpu_peak=78, level=.7, peak=.82)

V2 = dict(top=16, chain_h=22, header=16, knobs=64, status=16, bottom=16, dashes="above", strips=True,
          half_style="bar", latch_mark="dot", groups="letters", small_labels=False, cpu_in_top=False)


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


def knobs(f, s, y, h, small):
    stub, cw = 10, (W - 10) // 4
    f.rect(0, y, stub - 2, h, "cell")
    for i, (name, val, unit, frac) in enumerate(s["knobs"]):
        x = stub + i * cw
        f.rect(x + 1, y, cw - 2, h, "cell")
        f.text_c(x + cw // 2, y + 1, name[:8], "muted", small=small)
        r = max(12, min(19, (h - 28) // 2))    # (today's rings: about 19 px)
        cy = y + 16 + r + (1 if h > 70 else 0)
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
    round1(sys.argv[1] if len(sys.argv) > 1 else "work/uimock")
