#!/usr/bin/env python3
"""The platform's panel overlay (README "Panel names", docs/ux/PLAN.md 2.7) as an SVG in millimetres: a sheet laid on
the top panel above the black keys, with cut-outs for the controls and the legends printed.

    tools/overlay.py [docs/ux/overlay.svg]     also writes the cut layer alone beside it, as
                                               -cut.svg and .dxf; -letter.pdf and -a4.pdf: the
                                               overlay at 1:1 over two pages, to print, and a
                                               reference card; and the pieces (below)

The pieces: the sheet cut into five overlays that each sit on their own controls, all on one
Letter page at 1:1 (-pieces.svg, .pdf, and its cut lines as -pieces-cut.svg and .dxf): the
stage buttons and the encoders, the block of eight (the buttons most renamed), and a strip
above each group of five black keys (their meanings with TRACKS held). Smaller than the sheet,
cheaper to have printed, and each lies flat on its own.

The cut-only files are for vinyl cutters, which would cut every legend and fill in the full
SVG too. The DXF is for cutters whose free software reads DXF but not SVG (Silhouette Studio's basic
edition): closed polylines in mm, y up. Layers: "cut" (outline and holes, 0.1 mm red hairlines), "print" (the panel colour and the
legends), "guide" (the measured controls, for checking; not printed or cut).

MEASURED (2026-11-04) from a 300 dpi flatbed scan of the unit's top, in two halves stitched
on the 22 features they share (0.9 px rms, 0.07 mm), deskewed on the white keys' centres.
The underside, flat on the glass, checks the scale: 402.6 mm end to end, against 380.4 mm of
panel plus the two cages (12.3 + 9.7 mm) from the top. The panel stood off the glass, so its
edges and the knobs are blurred: centres are good to about 0.2 mm, edges to about 0.5 mm.
"""
import sys

# --- measured: scan pixels at 300 dpi, deskewed (work/scan/, not committed) ---
PX0, PY0 = 58.5, 483              # the panel's left end (inside the cage) and its back edge
MM_X = MM_Y = 300 / 25.4          # px per mm, both axes (a flatbed scan)

STAGE_BTN = [395.2, 748.3, 1097.6, 1448.6, 1801.3]   # x, buttons at y BTN_Y1
BTN_Y1, BTN_Y2 = 740, 1000.5
MEM_BTN = [2803.7, 3057.1, 3310.5]            # -, +, SAVE at y BTN_Y1
TAP_X = 3564.9
NAV_BTN = [2803.3, 3056.5, 3309.1, 3564.4]    # MENU, DOWN, UP, OK at y BTN_Y2
ENC = [(388.8, 1003.0), (739.9, 1002.1), (1088.0, 1003.1), (1446.5, 1001.2), (1799.4, 1001.8)]
LED_STAGE_DX, LED_Y = -66, 645                # a stage LED: left of its button's centre
LED_TAP = (3502.7, 643.1)
LED_OCT = [(2997.2, 906.7), (3377.1, 906.5)]  # down, up
SCREEN = (2079.7, 552.5, 458, 605)            # the display's window: x, y, w, h (no bezel)
SPEAKER = [(3864, 743, 508, 91), (3864, 891, 508, 91), (3864, 1039, 508, 91)]
WHITE_KEYS = [195.8, 397.7, 598.2, 798.5, 997.9, 1200.8, 1400.8, 1601.9, 1801.3, 2001.6, 2202.7,
              2403.5, 2603.3, 2804.8, 3006.3, 3204.7, 3406.5, 3605.9, 3806.2, 4007.1, 4210.3, 4411.0]
BLACK_KEYS = [297.8, 498.3, 898.2, 1102.1, 1299.0, 1701.6, 1902.1, 2301.7, 2502.3, 2704.1,
              3104.8, 3305.7, 3705.7, 3905.5, 4107.0]   # round, about 12 mm, centres at y 1368
BLACK_TOP = 1298                              # the black keys' top edge
SHEET = (70.5, 495, 4539.5, 1286)             # the sheet: 1 mm inside the cages, the back
                                              # edge and the black keys
GUIDE_BTN, GUIDE_KNOB = (180, 75), 105        # the buttons and knob tops as scanned, px

# --- the cut-outs, mm ---
BTN_W, BTN_H, BTN_R = 18, 8, 4                # the buttons are about 16 × 6 mm: 1 mm clear
ENC_D = 14                                    # the knobs (about 11 mm) pass through
LED_D = 3.5
SCREEN_PAD = 1.5             # the window as scanned is blurred
SLOT_PAD = 1

KEY_LEGEND = 2.6                              # the black keys' legends, mm (a strip each group)
CREAM, CYAN, AMBER, GREEN, PANEL, CUT = "#ecebe5", "#63d0e6", "#f3c34a", "#8fd88a", "#283041", "#ff0000"

# The black keys with TRACKS held, left to right (docs/ux/PLAN.md 2.7; alone every key plays a
# note, and the white keys always do): a track's mute, the focused track's states, the scenes.
BLACK_TRACKS = ["M1", "M2", "M3", "M4", "M5", "ST 1", "ST 2", "ST 3", "ST 4", "ST 5",
                "SC 1", "SC 2", "SC 3", "SC 4", "SC 5"]


def black_keys():
    return BLACK_KEYS
FONT = "Barlow Condensed, Arial Narrow, sans-serif"


def mx(px): return (px - PX0) / MM_X
def my(py): return (py - PY0) / MM_Y
def f(v): return ("%.2f" % v).rstrip("0").rstrip(".")


LEGENDS = []                                # every legend drawn: (x, y, text, size, anchor), mm
PAPER = {"letter": (279.4, 215.9), "a4": (297.0, 210.0)}   # landscape, mm


class Svg:
    def __init__(self):
        self.out = []
        self.cuts = []                      # ("rrect", cx, cy, w, h, r) / ("circle", cx, cy, d)

    def add(self, s):
        self.out.append(s)

    def rrect(self, x, y, w, h, r, **a):    # centred on x, y
        if a.get("stroke") == CUT:
            self.cuts.append(("rrect", x, y, w, h, r))
        self.add('<rect x="%s" y="%s" width="%s" height="%s" rx="%s" %s/>' % (
            f(x - w / 2), f(y - h / 2), f(w), f(h), f(r), attrs(a)))

    def circle(self, x, y, d, **a):
        if a.get("stroke") == CUT:
            self.cuts.append(("circle", x, y, d))
        self.add('<circle cx="%s" cy="%s" r="%s" %s/>' % (f(x), f(y), f(d / 2), attrs(a)))

    def text(self, x, y, s, size, fill=CREAM, anchor="middle", weight=600):
        LEGENDS.append((x, y, s, size, anchor))
        s = s.replace("&", "&amp;").replace("<", "&lt;")
        self.add('<text x="%s" y="%s" font-family="%s" font-size="%s" font-weight="%d" fill="%s" '
                 'text-anchor="%s" letter-spacing="0.25">%s</text>' % (f(x), f(y), FONT, f(size), weight,
                                                                      fill, anchor, s))


def attrs(a):
    return " ".join('%s="%s"' % (k.replace("_", "-"), v) for k, v in a.items())


def build():
    del LEGENDS[:]
    s = Svg()
    x0, y0, x1, y1 = mx(SHEET[0]), my(SHEET[1]), mx(SHEET[2]), my(SHEET[3])
    sw, sh = x1 - x0, y1 - y0
    cut = dict(fill="none", stroke=CUT, stroke_width="0.1")
    holes = []                              # (kind, x, y, w, h) in mm, sheet-relative later

    for x in STAGE_BTN + MEM_BTN + [TAP_X]:
        holes.append(("btn", mx(x), my(BTN_Y1)))
    for x in NAV_BTN:
        holes.append(("btn", mx(x), my(BTN_Y2)))
    for x, y in ENC:
        holes.append(("enc", mx(x), my(y)))
    for x in STAGE_BTN:
        holes.append(("led", mx(x + LED_STAGE_DX), my(LED_Y)))
    for x, y in [LED_TAP] + LED_OCT:
        holes.append(("led", mx(x), my(y)))

    s.add('<svg xmlns="http://www.w3.org/2000/svg" xmlns:inkscape="http://www.inkscape.org/namespaces/inkscape" '
          'width="%smm" height="%smm" viewBox="%s %s %s %s">' % (f(sw), f(sh), f(x0), f(y0), f(sw), f(sh)))
    s.add("<title>ELZ_1 platform overlay</title>")

    # --- print ---
    s.add('<g id="print" inkscape:groupmode="layer" inkscape:label="print">')
    s.add('<rect x="%s" y="%s" width="%s" height="%s" fill="%s"/>' % (f(x0), f(y0), f(sw), f(sh), PANEL))
    # Four layers, one colour each: PLAN 2.7's columns, CREAM the control alone, CYAN with TRACKS
    # held (or the SET face, which TRACKS tapped latches), AMBER with KEEP held; and GREEN the
    # stage buttons in the set, the sixth chain (the user's call, 2026-11-18: a fourth colour if
    # it covers everything).
    # The block of eight is renamed (PLAN 2.1): [MEMORY -] UP, [MEMORY +] KEEP, [SAVE] NO, [TAP]
    # REC; [MENU] DOWN, [DOWN] TRACKS, [UP] OK, [OK] PLAY. The LEDs: TAP's is REC's, the two
    # octave LEDs sit by TRACKS (lit: the SET face) and OK (blinks: something waits or asks).
    by = my(BTN_Y1)
    stages = ["SOURCE", "MIDI FX", "VOICE", "INSERT", "MIX"]
    set_stages = ["SONG", "SEND A", "SEND B", "INSERT: MASTER", "MIX: LIST"]
    for i, x in enumerate(STAGE_BTN):
        lx = mx(x + LED_STAGE_DX)
        s.text(lx + 3, my(LED_Y) + 1.25, stages[i], 3.6, anchor="start")
        s.text(mx(x), by + 7.2, "T%d · MUTE" % (i + 1), 2.3, CYAN)
        s.text(mx(x), by + 10.2, set_stages[i], 2.3, GREEN)
    for i, (x, y) in enumerate(ENC):
        s.text(mx(x), my(y) + 10.2, ["SELECT", "1", "2", "3", "4"][i], 3.2 if i else 2.9)
        s.text(mx(x), my(y) + 13.4, "T%d LEVEL" % (i + 1), 2.3, CYAN)
    # the top row of the block: UP, KEEP, NO, REC
    for x, top, low, low_c in zip(MEM_BTN + [TAP_X], ["UP", "KEEP", "NO", "REC"],
                                  ["TRANSPOSE +", "TAP: SAVE SONG", "BACK", "KEEP LAST"],
                                  [CYAN, CREAM, CYAN, AMBER]):
        if top != "REC":                    # REC's name goes by its LED, as TAP's did
            s.text(mx(x), by - 4.8, top, 3.0)
        s.text(mx(x), by + 7.2, low, 2.3 if len(low) < 10 else 1.9, low_c)
    s.text(mx(LED_TAP[0]) + 2.8, my(LED_TAP[1]) + 1.2, "REC", 3.2, anchor="start")
    s.text(mx(MEM_BTN[1]), by + 10.2, "HOLD + KEY: STORE", 1.9, AMBER)
    s.text(mx(MEM_BTN[2]), by + 10.2, "HOLD + OK: ALL OFF", 1.9)
    s.text(mx(LED_OCT[0][0]) + 2.8, my(LED_OCT[0][1]) + 1.1, "SET", 2.6, anchor="start")
    s.text(mx(LED_OCT[1][0]) + 2.8, my(LED_OCT[1][1]) + 1.1, "WAITS", 2.6, anchor="start")
    ny = my(BTN_Y2)
    for x, top, low, low_c in zip(NAV_BTN, ["DOWN", "TRACKS", "OK", "PLAY"],
                                  ["TRANSPOSE −", "TAP: FACE", "YES · NOW · LATCH", "▶ / ■"],
                                  [CYAN, CREAM, CREAM, CREAM]):
        s.text(mx(x), ny + 7.6, top, 3.0)
        s.text(mx(x), ny + 10.8, low, 2.3 if len(low) < 10 else 1.9, low_c)
    s.text(mx(NAV_BTN[3]), ny + 13.6, "HOLD + TURN: TEMPO", 1.9)
    # the signal flow and the colour key, above the speaker
    rx = mx(SPEAKER[0][0] + SPEAKER[0][2] / 2)
    s.text(rx, my(569), "SOURCE → MIDI FX → VOICE → INSERT → MIX", 2.6)
    s.text(rx, my(612), "CREAM: ALONE", 2.3)
    s.text(rx, my(646), "CYAN: TRACKS HELD, OR THE SET FACE", 2.3, CYAN)
    s.text(rx, my(680), "AMBER: KEEP HELD · KEEP + BLACK KEY: STORE", 2.0, AMBER)
    s.text(rx, my(714), "GREEN: THE SET (TRACKS + THE FOCUSED TRACK'S KEY)", 1.9, GREEN)
    # the black keys, with TRACKS held, above them where they sit; the white keys are notes
    for i, x in enumerate(black_keys()):
        if BLACK_TRACKS[i]:
            s.text(mx(x), y1 - 4.6, BLACK_TRACKS[i], KEY_LEGEND, CYAN)
    s.add("</g>")

    # --- cut ---
    s.add('<g id="cut" inkscape:groupmode="layer" inkscape:label="cut">')
    s.rrect(x0 + sw / 2, y0 + sh / 2, sw, sh, 2, **cut)
    for kind, x, y in holes:
        if kind == "btn":
            s.rrect(x, y, BTN_W, BTN_H, BTN_R, **cut)
        elif kind == "enc":
            s.circle(x, y, ENC_D, **cut)
        else:
            s.circle(x, y, LED_D, **cut)
    sx, sy, sw2, sh2 = SCREEN
    s.rrect(mx(sx + sw2 / 2), my(sy + sh2 / 2), sw2 / MM_X + 2 * SCREEN_PAD, sh2 / MM_Y + 2 * SCREEN_PAD, 3, **cut)
    for x, y, w, h in SPEAKER:
        hh = h / MM_Y + 2 * SLOT_PAD
        s.rrect(mx(x + w / 2), my(y + h / 2), w / MM_X + 2 * SLOT_PAD, hh, hh / 2, **cut)
    s.add("</g>")

    # --- guide: what was measured (not printed) ---
    g = dict(fill="none", stroke="#9aa6bd", stroke_width="0.15", stroke_dasharray="0.6 0.6")
    s.add('<g id="guide" inkscape:groupmode="layer" inkscape:label="guide (not printed)" opacity="0.8">')
    for x in STAGE_BTN + MEM_BTN + [TAP_X]:
        s.rrect(mx(x), my(BTN_Y1), GUIDE_BTN[0] / MM_X, GUIDE_BTN[1] / MM_Y, 3, **g)
    for x in NAV_BTN:
        s.rrect(mx(x), my(BTN_Y2), GUIDE_BTN[0] / MM_X, GUIDE_BTN[1] / MM_Y, 3, **g)
    for x, y in ENC:
        s.circle(mx(x), my(y), GUIDE_KNOB / MM_X, **g)
    s.add("</g>")
    s.add("</svg>")
    return "\n".join(s.out) + "\n", (sw, sh), holes, s.cuts, (x0, y0)


def cut_svg(cuts, origin, size):
    """The cut shapes alone: black hairlines, no fill, no text; mm."""
    ox, oy = origin
    w, h = size
    out = ['<svg xmlns="http://www.w3.org/2000/svg" width="%smm" height="%smm" viewBox="0 0 %s %s">' % (
        f(w), f(h), f(w), f(h)), "<title>ELZ_1 platform overlay: cut lines</title>"]
    st = 'fill="none" stroke="#000000" stroke-width="0.1"'
    for c in cuts:
        if c[0] == "circle":
            _, x, y, d = c
            out.append('<circle cx="%s" cy="%s" r="%s" %s/>' % (f(x - ox), f(y - oy), f(d / 2), st))
        else:
            _, x, y, cw, ch, r = c
            out.append('<rect x="%s" y="%s" width="%s" height="%s" rx="%s" %s/>' % (
                f(x - cw / 2 - ox), f(y - ch / 2 - oy), f(cw), f(ch), f(min(r, cw / 2, ch / 2)), st))
    out.append("</svg>")
    return "\n".join(out) + "\n"


def dxf(cuts, origin, height):
    """The cut shapes as DXF R12: a closed POLYLINE each (arcs as vertex bulges), mm, the
    sheet's bottom-left corner at 0,0 and y up."""
    ox, oy = origin
    out = ["0", "SECTION", "2", "HEADER", "9", "$INSUNITS", "70", "4", "0", "ENDSEC",
           "0", "SECTION", "2", "ENTITIES"]
    b = 0.41421356                          # bulge of a quarter circle: tan(90° / 4)

    def poly(pts):                          # [(x, y, bulge to the next)], closed
        out.extend(["0", "POLYLINE", "8", "CUT", "66", "1", "70", "1"])
        for x, y, bg in pts:
            out.extend(["0", "VERTEX", "8", "CUT", "10", "%.3f" % (x - ox), "20", "%.3f" % (height - (y - oy)),
                        "42", "%.6f" % bg])
        out.extend(["0", "SEQEND"])

    for c in cuts:
        if c[0] == "circle":
            _, x, y, d = c
            r = d / 2                       # two half circles
            poly([(x - r, y, 1.0), (x + r, y, 1.0)])
        else:
            _, x, y, w, h, r = c
            r = min(r, w / 2, h / 2)
            l, rt, t_, bt = x - w / 2, x + w / 2, y - h / 2, y + h / 2
            # clockwise in SVG's y-down is counter-clockwise once flipped: bulges positive
            pts = [(l + r, t_, 0), (rt - r, t_, b), (rt, t_ + r, 0), (rt, bt - r, b),
                   (rt - r, bt, 0), (l + r, bt, b), (l, bt - r, 0), (l, t_ + r, b)]
            poly([(px, py, -bg) for px, py, bg in pts])   # y flips: the turn direction too
    out.extend(["0", "ENDSEC", "0", "EOF"])
    return "\n".join(out) + "\n"


CARD = [  # the reference card: what the sheet has no room for (README "The grammar", PLAN 2.7)
    ("The grammar", None),
    ("1. tap a thing", "go to it, or toggle it: a stage (again: its next page), a mute, a state, a scene"),
    ("2. hold a thing + turn", "its knobs: a stage (the peek), a track (its sound), a scene (morph), PLAY (tempo)"),
    ("3. hold a thing + OK", "switch it: a stage bypassed, a track soloed, the keys latched"),
    ("4. a track + REC / PLAY", "that button, for that track (record there, relaunch)"),
    ("5. KEEP + a target", "keep it there: a state, a scene; a track kept as audio; REC: the last bars"),
    ("6. on the grid", "what changes the music waits and blinks; double tap: now; OK: all now"),
    ("7. OK is yes, NO is no", "NO held + a thing: not that one; TRACKS + NO: BACK, one step"),
    ("no long press", "one timing window: a double tap (0.4 s) means now"),
    ("Not on the sheet", None),
    ("SELECT", "a loaded stage: its pages, both ways; empty: its module, OK loads; the set's SONG: the song"),
    ("a stage held + SELECT", "that stage's module; let go: load it (NO first: nothing; OK: load, go on)"),
    ("TRACKS + the focused key", "the set, a sixth chain: SONG, SEND A, SEND B, INSERT, MIX"),
    ("the set's pages", "SONG: song, feel & name; INSERT (master): EQ, dynamics; MIX: the list"),
    ("a pick page", "encoder 1 picks the part, 2-4 set it: fm's matrix, ops, env; the set's dynamics"),
    ("TRACKS + a track + others", "a key group: the keys play them together"),
    ("MIX, again", "the list: SELECT moves the line, 1 sets it, 2-4 the next three"),
    ("REC", "stopped: armed, PLAY or a key starts; playing: on the grid; again: the end"),
    ("REC on a full track", "dub; REC again: replace; again: the end. NO held wipes"),
    ("seq's step page, REC lit", "keys write steps; encoder 1 forward: a rest"),
    ("PLAY held + REC taps", "tap the tempo"),
    ("KEEP + T1-T5 key", "bounce that track to audio in place"),
    ("NO held + OK", "panic: every note off"),
    ("NO, something waiting", "all of it off; NO held + one target: that one off"),
    ("a stage held + OK", "bypass it (MIX: the track muted)"),
    ("a scene key held + turn", "morph toward it: let go, it stays; OK takes it, NO puts it back"),
    ("TRACKS + UP / DOWN", "transpose the focused track"),
    ("SONG, playing: OK", "the song loads behind; OK again: the cut on the grid"),
    ("TRACKS + OK", "cut to the song behind (cued: now)"),
    ("TRACKS + PLAY", "the song behind: its scene, mutes, tempo, key (again: out)"),
    ("KEEP + a white key", "the song heard into that key's list (A-V), anywhere"),
    ("SONG: TRACKS + white", "show only that list (again: all)"),
    ("SONG: NO + white", "the song out of that list"),
    ("NO held + KEEP", "the song shown on SONG, to the trash"),
    ("KEEP on a new song", "a copy of what plays, under a new name"),
    ("three power clicks", "the launcher; its first line goes back to the set"),
]


def card(paper="a4"):
    """A third page: the gestures the sheet has no room for, black on white."""
    W, H = PAPER[paper]
    col_w = (W - 24) / 2
    fs = 3.3 * col_w / 136.5                # (A4's columns; narrower on Letter)
    out = ['<svg xmlns="http://www.w3.org/2000/svg" width="%smm" height="%smm" viewBox="0 0 %s %s">' % (f(W), f(H), f(W), f(H)),
           '<rect width="%s" height="%s" fill="#ffffff"/>' % (f(W), f(H)),
           '<text x="12" y="16" font-family="%s" font-size="6" font-weight="700" fill="#000">Shuttle: '
           'the reference card</text>' % FONT,
           '<text x="12" y="23" font-family="%s" font-size="3.4" fill="#444">the overlay names each control '
           'alone (cream), with TRACKS held (cyan), with KEEP held (amber) and in the set (green); the README has the rest</text>' % FONT]
    y, col = 34.0, 0
    for k, v in CARD:
        if v is None:
            if k == "Not on the sheet":
                y, col = 34.0, 1
            x = 12 + col * col_w
            out.append('<text x="%s" y="%s" font-family="%s" font-size="4.6" font-weight="700" fill="#000">%s</text>'
                       % (f(x), f(y), FONT, k))
            y += 7
            continue
        x = 12 + col * col_w
        esc = lambda t: t.replace("&", "&amp;").replace("<", "&lt;")
        out.append('<text x="%s" y="%s" font-family="%s" font-size="%s" font-weight="700" fill="#000">%s</text>'
                   % (f(x), f(y), FONT, f(fs), esc(k)))
        out.append('<text x="%s" y="%s" font-family="%s" font-size="%s" fill="#222">%s</text>'
                   % (f(x + 44 * fs / 3.3), f(y), FONT, f(fs), esc(v)))
        y += 6.1
    out.append("</svg>")
    return "\n".join(out) + "\n"


def tiles(svg, size, paper="a4"):
    """The overlay at 1:1 over two landscape pages, for printing at "actual size": each
    page has a 100 mm bar to check the printer didn't scale it, and the overlap between the
    halves is marked so they can be taped edge to edge."""
    w, h = size
    body = svg.split("\n", 1)[1].rsplit("</svg>", 1)[0]       # the content, without its <svg>
    vb = svg.split('viewBox="', 1)[1].split('"', 1)[0].split()
    x0, y0 = float(vb[0]), float(vb[1])
    half, lap = w / 2, 15.0
    pages = []
    for n, (a, b) in enumerate([(0, half + lap), (half - lap, w)]):
        tw, left = b - a, 12.0
        W, H = PAPER[paper]
        out = ['<svg xmlns="http://www.w3.org/2000/svg" xmlns:inkscape="http://www.inkscape.org/namespaces/inkscape" '
               'width="%smm" height="%smm" viewBox="0 0 %s %s">' % (f(W), f(H), f(W), f(H)),
               '<rect width="%s" height="%s" fill="#ffffff"/>' % (f(W), f(H))]
        out.append('<text x="12" y="14" font-family="%s" font-size="4" fill="#000">ELZ_1 overlay, %s half '
                   '(print at 100 %%, actual size)</text>' % (FONT, ["left", "right"][n]))
        top = 30.0
        out.append('<svg x="%s" y="%s" width="%s" height="%s" viewBox="%s %s %s %s">' % (
            f(left), f(top), f(tw), f(h), f(x0 + a), f(y0), f(tw), f(h)))
        out.append(body)
        out.append("</svg>")
        # the overlap: the other half starts (or ends) here; trim one copy along this line
        lx = left + (half + lap - a if n == 0 else lap * 2)
        mx_ = left + (half - a)
        out.append('<line x1="%s" y1="%s" x2="%s" y2="%s" stroke="#000" stroke-width="0.2" '
                   'stroke-dasharray="1 1"/>' % (f(mx_), f(top - 6), f(mx_), f(top + h + 6)))
        out.append('<text x="%s" y="%s" font-family="%s" font-size="3" fill="#000" text-anchor="middle">'
                   '%s</text>' % (f(mx_), f(top - 8), FONT, "trim here, tape to the right half" if n == 0
                                  else "the left half's edge"))
        # the scale check
        by = top + h + 20
        out.append(scale_bar(12, by))
        out.append('<text x="12" y="%s" font-family="%s" font-size="3.5" fill="#000">this bar is 100 mm: '
                   'measure it before cutting. The sheet is %.1f × %.1f mm; red: cut; dashed grey: '
                   'the controls as scanned.</text>' % (
                       f(by + 12), FONT, w, h))
        k_type4 = (ENC[4][0] - ENC[0][0]) / MM_X
        k_keys = (WHITE_KEYS[-1] - WHITE_KEYS[0]) / MM_X
        out.append('<text x="12" y="%s" font-family="%s" font-size="3.5" fill="#000">to check against the unit: '
                   'TYPE to knob 4, centre to centre, %.1f mm; white key 1 to 22, centre to centre, %.1f mm.</text>'
                   % (f(by + 18), FONT, k_type4, k_keys))
        out.append("</svg>")
        pages.append("\n".join(out) + "\n")
    return pages


def scale_bar(x, y):
    """A 100 mm bar, to check a print wasn't scaled."""
    out = ['<rect x="%s" y="%s" width="100" height="4" fill="none" stroke="#000" stroke-width="0.2"/>' % (f(x), f(y))]
    for k in range(11):
        out.append('<line x1="%s" y1="%s" x2="%s" y2="%s" stroke="#000" stroke-width="0.2"/>' % (
            f(x + 10 * k), f(y), f(x + 10 * k), f(y + (4 if k % 5 else 6))))
    return "\n".join(out)


def _box(c):
    """A cut shape's bounds, mm."""
    if c[0] == "circle":
        return c[1] - c[3] / 2, c[2] - c[3] / 2, c[1] + c[3] / 2, c[2] + c[3] / 2
    return c[1] - c[3] / 2, c[2] - c[4] / 2, c[1] + c[3] / 2, c[2] + c[4] / 2


PIECE_PAD = 2.5                             # the edge beyond a piece's holes and legends, mm


def pieces():
    """The five pieces as (name, x0, y0, x1, y1) on the sheet, mm: each the bounds of its own
    holes and legends and a margin. The controls end at the screen, the block at the speaker;
    the strips run along the black keys' top edge, a group of five each. Call after build()."""
    _, _, _, cuts, _ = build()
    keys_y = my(SHEET[3]) - 8               # below this: the black keys' legends
    screen_l, speaker_l = mx(SCREEN[0]), mx(SPEAKER[0][0])
    groups = {"controls": [], "block": []}
    for c in cuts:
        x0, y0, x1, y1 = _box(c)
        if x1 - x0 > 30 or y1 - y0 > 30 or x0 > speaker_l - 2:
            continue                        # the sheet, the screen, the speaker: in no piece
        groups["controls" if x1 < screen_l else "block"].append((x0, y0, x1, y1))
    for x, y, t, size, anchor in LEGENDS:
        w = (0.5 * size + 0.25) * len(t)     # (a condensed face, and the 0.25 letter spacing)
        x0 = x - w / 2 if anchor == "middle" else x
        if y > keys_y or x > speaker_l - 2:  # (the colour key, centred over the speaker: on the page)
            continue
        groups["controls" if x0 < screen_l else "block"].append((x0, y - size, x0 + w, y + 0.3 * size))
    out = []
    bottom = my(SHEET[3])
    top = bottom - 4.6 - KEY_LEGEND - 0.8   # the strips: the legends at bottom - 4.6
    for name in ("controls", "block"):
        b = groups[name]
        out.append((name, min(v[0] for v in b) - PIECE_PAD, min(v[1] for v in b) - PIECE_PAD,
                    max(v[2] for v in b) + PIECE_PAD, min(max(v[3] for v in b) + PIECE_PAD, top - 0.5)))
    keys = black_keys()
    for g in range(3):
        xs = [mx(k) for k in keys[5 * g:5 * g + 5]]
        out.append(("keys %d" % (g + 1), xs[0] - 8, top, xs[-1] + 8, bottom))
    return out


def _body(svg):
    """The overlay's content without its <svg> and without the guide layer."""
    body = svg.split("\n", 1)[1].rsplit("</svg>", 1)[0]
    i = body.index('<g id="guide"')
    return body[:i] + body[body.index("</g>", i) + 4:]


def pieces_page(svg, paper="letter"):
    """The five pieces at 1:1 on one landscape page: each the overlay's own drawing clipped to
    it, its outline red (cut), its name under it; a title, the colour key and the 100 mm bar.
    Returns (svg, [(name, x, y, w, h)]) in page mm."""
    W, H = PAPER[paper]
    body = _body(svg)
    vb = svg.split('viewBox="', 1)[1].split('"', 1)[0].split()
    out = ['<svg xmlns="http://www.w3.org/2000/svg" xmlns:inkscape="http://www.inkscape.org/namespaces/inkscape" '
           'width="%smm" height="%smm" viewBox="0 0 %s %s">' % (f(W), f(H), f(W), f(H)),
           '<rect width="%s" height="%s" fill="#ffffff"/>' % (f(W), f(H)),
           '<text x="12" y="16" font-family="%s" font-size="4.4" font-weight="700" fill="#000">Shuttle: the panel '
           'overlay in five pieces (print at 100 %%, actual size; red: cut)</text>' % FONT,
           '<text x="12" y="22" font-family="%s" font-size="3" fill="#000">The two larger pieces sit on their '
           'controls, the buttons and knobs through the holes; each strip lies just behind its five black keys.</text>' % FONT]
    placed, x, y, row_h = [], 12.0, 28.0, 0.0
    for name, x0, y0, x1, y1 in pieces():
        w, h = x1 - x0, y1 - y0
        if x + w > W - 12:                  # the next row
            x, y, row_h = 12.0, y + row_h + 9, 0.0
        out.append('<svg x="%s" y="%s" width="%s" height="%s" viewBox="%s %s %s %s">' % (
            f(x), f(y), f(w), f(h), f(x0), f(y0), f(w), f(h)))
        out.append(body)
        out.append("</svg>")
        out.append('<rect x="%s" y="%s" width="%s" height="%s" rx="2" fill="none" stroke="%s" stroke-width="0.1"/>' % (
            f(x), f(y), f(w), f(h), CUT))
        out.append('<text x="%s" y="%s" font-family="%s" font-size="2.8" fill="#444">%s</text>' % (
            f(x), f(y + h + 4), FONT, {"controls": "the stage buttons and the encoders", "block": "the block of eight",
                                       }.get(name, "the black keys, group %s (TRACKS held)" % name[-1])))
        placed.append((name, x, y, w, h))
        x, row_h = x + w + 6, max(row_h, h)
    ky = y + row_h + 14
    for i, (t, c) in enumerate([("SOURCE → MIDI FX → VOICE → INSERT → MIX: a track's chain, the stage buttons", "#000"),
                                ("CREAM: alone", "#555"), ("CYAN: TRACKS held, or the SET face", "#1b8aa3"),
                                ("AMBER: KEEP held; KEEP + a black key: store", "#b07d00"),
                                ("GREEN: the set (TRACKS + the focused track's key)", "#3c8a37")]):
        out.append('<text x="12" y="%s" font-family="%s" font-size="3.2" fill="%s">%s</text>' % (f(ky + 5 * i), FONT, c, t))
    out.append(scale_bar(12, ky + 29))
    out.append('<text x="12" y="%s" font-family="%s" font-size="3.2" fill="#000">this bar is 100 mm: measure it '
               'before cutting.</text>' % (f(ky + 41), FONT))
    out.append("</svg>")
    return "\n".join(out) + "\n", placed


def pieces_cuts(placed):
    """The pieces' cut lines on the page: each outline and the holes inside it, page mm."""
    _, _, _, cuts, _ = build()
    boxes = {p[0]: p for p in pieces()}
    out = []
    for name, x, y, w, h in placed:
        _, x0, y0, x1, y1 = boxes[name]
        out.append(("rrect", x + w / 2, y + h / 2, w, h, 2))
        for c in cuts:
            b = _box(c)
            if x0 <= b[0] and b[2] <= x1 and y0 <= b[1] and b[3] <= y1 and b[2] - b[0] <= 30 and b[3] - b[1] <= 30:
                out.append((c[0], c[1] - x0 + x, c[2] - y0 + y) + tuple(c[3:]))
    return out


def main(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    path = argv[0] if argv else "docs/ux/overlay.svg"
    svg, (w, h), holes, cuts, origin = build()
    with open(path, "w") as fh:
        fh.write(svg)
    print("%s: %.1f × %.1f mm, %d holes + screen + 3 speaker slots" % (path, w, h, len(holes)))
    cpath = path.rsplit(".", 1)[0] + "-cut.svg"
    with open(cpath, "w") as fh:
        fh.write(cut_svg(cuts, origin, (w, h)))
    print("%s: the cut lines alone" % cpath)
    dpath = path.rsplit(".", 1)[0] + ".dxf"
    with open(dpath, "w") as fh:
        fh.write(dxf(cuts, origin, h))
    print("%s: %d closed cut paths" % (dpath, len(cuts)))
    # the print tiles, and a PDF of them when rsvg-convert is there
    import os, shutil, subprocess, tempfile
    base = path.rsplit(".", 1)[0]
    page, placed = pieces_page(svg, "letter")
    with open(base + "-pieces.svg", "w") as fh:
        fh.write(page)
    W, H = PAPER["letter"]
    pc = pieces_cuts(placed)
    with open(base + "-pieces-cut.svg", "w") as fh:
        fh.write(cut_svg(pc, (0, 0), (W, H)))
    with open(base + "-pieces.dxf", "w") as fh:
        fh.write(dxf(pc, (0, 0), H))
    print("%s-pieces.svg, -pieces-cut.svg, .dxf: five pieces on one Letter page, %d cut paths" % (base, len(pc)))
    tmp = tempfile.mkdtemp(dir=os.environ.get("TMPDIR"))
    jobs = [(base + "-%s.pdf" % paper, tiles(svg, (w, h), paper) + [card(paper)]) for paper in ("letter", "a4")]
    jobs.append((base + "-pieces.pdf", [page]))
    for ppath, pages in jobs:
        files = []
        for i, pg in enumerate(pages):
            files.append(os.path.join(tmp, "%s-%d.svg" % (os.path.basename(ppath), i)))
            with open(files[-1], "w") as fh:
                fh.write(pg)
        if shutil.which("rsvg-convert"):
            subprocess.run(["rsvg-convert", "-f", "pdf", "-o", ppath] + files, check=True)
            print("%s: %d page%s" % (ppath, len(files), "s" if len(files) > 1 else ""))
        else:
            print("no rsvg-convert: the pages are in %s" % tmp)
    if shutil.which("rsvg-convert"):
        shutil.rmtree(tmp)


if __name__ == "__main__":
    main()
