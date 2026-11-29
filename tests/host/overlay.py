# SPDX-License-Identifier: MIT
"""tools/overlay.py's pieces: the sheet cut into five overlays (the stage buttons and encoders,
the block of eight, three strips for the black keys' groups of five), laid out on one Letter
page; and the whole sheet over two Letter pages.

Each control's hole falls whole inside exactly one piece, each legend of those controls inside
the piece of its control, the pieces don't overlap on the sheet or on the page, and the page
holds them with its margins."""
import os
import sys
import tempfile

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
sys.path.insert(0, os.path.join(ROOT, "tools"))
import overlay as O  # noqa: E402

bad = n = 0


def check(ok, what):
    global bad, n
    n += 1
    if not ok:
        bad += 1
        print("FAIL overlay:", what)


def inside(box, x0, y0, x1, y1):
    return box[1] <= x0 and x1 <= box[3] and box[2] <= y0 and y1 <= box[4]


svg, size, holes, cuts, origin = O.build()
P = O.pieces()
check([p[0] for p in P] == ["controls", "block", "keys 1", "keys 2", "keys 3"], "the five pieces: %s" % [p[0] for p in P])

# every button, encoder and LED hole whole in one piece (the screen and the speaker in none)
for c in cuts:
    if c[0] == "circle":
        x0, y0, x1, y1 = c[1] - c[3] / 2, c[2] - c[3] / 2, c[1] + c[3] / 2, c[2] + c[3] / 2
    else:
        x0, y0, x1, y1 = c[1] - c[3] / 2, c[2] - c[4] / 2, c[1] + c[3] / 2, c[2] + c[4] / 2
    if x1 - x0 > 30 or y1 - y0 > 30:        # the sheet's outline and the screen's window
        continue
    if x0 > O.mx(O.SPEAKER[0][0]) - 2:       # the speaker's slots
        continue
    hits = [p[0] for p in P if inside(p, x0, y0, x1, y1)]
    check(len(hits) == 1, "a hole at %.1f, %.1f mm in %s" % (c[1], c[2], hits or "no piece"))

# the legends of those controls: whole in a piece (a condensed face: about half the size a letter)
for x, y, s, size_, anchor in O.LEGENDS:
    w = (0.5 * size_ + 0.25) * len(s)       # (and the 0.25 mm letter spacing)
    x0 = x - w / 2 if anchor == "middle" else x
    if x > O.mx(O.SPEAKER[0][0]) - 2:        # the colour key over the speaker, by its centre: on the page instead
        continue
    hits = [p[0] for p in P if inside(p, x0, y - size_, x0 + w, y + 0.3 * size_)]
    check(len(hits) == 1, "the legend %r at %.1f, %.1f mm in %s" % (s, x, y, hits or "no piece"))

# the pieces apart on the sheet, inside it
for i, a in enumerate(P):
    sx0, sy0 = origin
    check(inside((None, sx0, sy0, sx0 + size[0], sy0 + size[1]), *a[1:]), "%s inside the sheet" % a[0])
    for b in P[i + 1:]:
        check(a[3] <= b[1] or b[3] <= a[1] or a[4] <= b[2] or b[4] <= a[2], "%s and %s overlap" % (a[0], b[0]))

# one Letter page holds them, 10 mm margins, apart
page, placed = O.pieces_page(svg, "letter")
W, H = O.PAPER["letter"]
check("SOURCE → MIDI FX → VOICE → INSERT → MIX" in page and "CYAN: TRACKS held" in page, "the page has the flow and the colour key")
check(page.startswith("<svg") and 'width="279.4mm"' in page and 'height="215.9mm"' in page, "a Letter page")
check(len(placed) == 5, "five placed: %d" % len(placed))
for i, (name, x, y, w, h) in enumerate(placed):
    check(10 <= x and x + w <= W - 10 and 10 <= y and y + h <= H - 10, "%s within the margins: %s" % (name, (x, y, w, h)))
    for name2, x2, y2, w2, h2 in placed[i + 1:]:
        check(x + w + 3 <= x2 or x2 + w2 + 3 <= x or y + h + 3 <= y2 or y2 + h2 + 3 <= y, "%s and %s too close" % (name, name2))

# the whole sheet over two Letter pages, the 100 mm bar on each
tiles = O.tiles(svg, size, "letter")
check(len(tiles) == 2 and all('width="279.4mm"' in t and "this bar is 100 mm" in t for t in tiles), "two Letter tiles")

# the tool writes them
out = os.path.join(tempfile.mkdtemp(dir=os.environ.get("TMPDIR")), "overlay.svg")
O.main([out])
for suffix in ("-pieces.svg", "-pieces-cut.svg", "-pieces.dxf"):
    check(os.path.exists(out[:-4] + suffix), "written: %s" % suffix)
print("%s overlay.py: %d checks" % ("FAIL" if bad else "ok", n))
sys.exit(bad != 0)
