#!/usr/bin/env python3
"""The memory cost of a journey (docs/ux/PLAN.md section 3): its vocabulary, the rows of the grammar
table (msdk/ui.h's ui_grammar[], table 2.7) it uses, against the rows that exist. tools/perform.py
feeds it every gesture it makes on the unit; each is matched to the one row that means it.

    tools/vocab.py --test        the matcher on a scripted journey, no unit

A gesture is read the way Shuttle reads it: what is held when a button, key or encoder moves. A
button let go with nothing done while it was down was a tap (a second within the double tap
window, a double tap); one held while something else moved was a shift or a held target, and the
row is the moved control's. The face (SOUND or SET) follows TRACKS's taps. A gesture that matches
no row is kept as `unmatched`, so a script doing something the grammar doesn't name shows up.
"""
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import budget                                           # noqa: E402

STAGES = ("OSCILLATOR", "ENVELOPE", "FILTER", "EFFECTS", "ARPSEQ")    # the five, as lab names them
DOUBLE = 0.4                                            # msdk/ui.h's one window
HOLD = 0.3                                              # NO held this long alone: the wipe


def black_number(k):
    """controls.h's key number -> the black key 1-15, or None for a white key (lab_tracks.black)."""
    if k % 8 < 5:
        return None
    return (k // 8) + 5 * (k % 8 - 5) + 1


class Vocab:
    def __init__(self, rows=None, clock=time.time):
        self.rows = rows if rows is not None else budget.rows_from_c(os.path.join(budget.ROOT, "msdk/ui.h"))
        self.clock = clock
        self.used, self.unmatched = {}, {}
        self.held, self.moved, self.since = [], set(), {}
        self.face, self.focus, self.last = "SOUND", None, (None, 0.0)
        self.keys = 0                                   # keys held down (a chord, for the latch)

    # what the script did
    def down(self, b):
        if self.held:
            self.moved.update(self.held)
            self.pressed(b)
            self.moved.add(b)                           # pressed under a hold: not a tap of its own
        self.held.append(b)
        self.since[b] = self.clock()

    def up(self, b):
        if b in self.held:
            self.held.remove(b)
        if b not in self.moved:
            if b == "NO" and self.clock() - self.since.get(b, 0) >= HOLD:
                self.use("NO", "wipe what passes while held")
            else:
                self.tapped(b)
        self.moved.discard(b)

    def key(self, k):
        self.moved.update(self.held)
        n = black_number(k)
        h = self.shift()
        if n and not h and self.face == "SET":         # latched: the grid, as with TRACKS held (A4)
            self.use("black keys", "the grid, as with TRACKS held (low: mutes)")
            return
        if n is None or not h:
            if h == "NO":
                self.use("NO", "held + a key: that note out of the take")
            else:
                self.use("black keys" if n else "white keys", "notes")
            return
        row = (n - 1) // 5                              # low, middle, high five
        now, (lk, lt) = self.clock(), self.last
        double = lk == ("key", k) and now - lt < DOUBLE
        self.last = (("key", k), now)
        if h == "TRACKS":
            if double:
                self.use("black keys", ("low five: the mute now", "middle five: the state now", "high five: the scene now")[row])
            else:
                self.use("black keys", ("low five: that track's mute, on the grid", "middle five: a state, on the grid",
                                        "high five: a scene, on the grid")[row])
        elif h == "KEEP":
            self.use("black keys", ("low five: the track kept as audio", "middle five: keep a state there",
                                    "high five: keep what is heard as a scene")[row])
        else:
            self.miss("black key %d with %s held" % (n, h))

    def notes(self, ks):
        """keys played as music (in time or step entry): the note rows, and the chord held for OK"""
        for k in ks:
            self.use("black keys" if black_number(k) else "white keys", "notes")

    def turn(self, e):
        self.moved.update(self.held)
        enc = "SELECT" if e == "TYPE" else "1-4"   # (the lab names the first encoder TYPE; the table SELECT, D34)
        h = self.held[-1] if self.held else None
        if h is None:
            self.use(enc, {("SELECT", "SOUND"): "the focused stage's pages (empty: its module, OK loads)",
                           ("SELECT", "SET"): "track 1's level", ("1-4", "SOUND"): "the page",
                           ("1-4", "SET"): "levels of tracks 2-5"}[(enc, self.face)])
        elif h == "PLAY" and enc == "1-4":
            self.use("1-4", "the tempo")
        elif h in STAGES and self.face == "SOUND":
            self.use(enc, "that stage's module (let go: load)" if enc == "SELECT" else "the peek: that stage's page")
        elif h in STAGES and enc == "1-4":
            self.use("1-4", "that track's sound (its VOICE's page 1)")
        else:
            self.miss("%s turned with %s held" % (e, h))

    # the matching
    def shift(self):
        for h in reversed(self.held):
            if h in ("TRACKS", "KEEP", "NO"):
                return h
        return None

    def pressed(self, b):
        h = self.held[-1]
        if b == "NO" and h == "TRACKS":
            self.use("NO", "BACK: the last destructive act undone (again: redone)")
        elif b == "OK" and h == "TRACKS":
            self.use("OK", "the set: in (on SONG page 1), or out")
        elif b == "OK" and h == "NO":
            self.use("OK", "panic: all notes off")
        elif b == "OK" and h in STAGES:
            self.use("OK", "bypass the stage" if self.face == "SOUND" else "solo the track")
        elif b == "REC" and h == "PLAY":
            self.use("REC", "tap the tempo")
        elif b == "REC" and h == "KEEP":
            self.use("REC", "keep the last bars just played")
        elif b == "REC" and h in STAGES and self.face == "SET":
            self.use("REC", "record on that track")
        elif b == "PLAY" and h in STAGES and self.face == "SET":
            self.use("PLAY", "relaunch the track")
        elif b in ("UP", "DOWN") and h == "TRACKS":
            self.use("UP / DOWN", "transpose")
        elif h == "NO":
            self.use("NO", "held + a waiting target: that one off")
        elif b in STAGES and h == "TRACKS":
            self.use("stage", "focus that track")   # on either face
        else:
            self.miss("%s pressed with %s held" % (b, h))

    def tapped(self, b, face=None):
        face = face or self.face
        now, (lb, lt) = self.clock(), self.last
        double = lb == b and now - lt < DOUBLE
        self.last = (b, now)
        if b in STAGES:
            if face == "SET":                           # latched: as with TRACKS held (A4)
                self.use("stage", "focus that track (latched: as with TRACKS held)")
            else:
                self.use("stage", "the focused one again: its next page" if b == self.focus else "focus the stage")
                self.focus = b
            return
        if b == "OK" and self.keys:
            self.use("OK", "latch the keys held")
            return
        mean = {"OK": "yes; else all that waits, now; else let the latch go", "NO": "call off all that waits or is asked",
                "REC": "record on the focused track", "PLAY": "play / stop", "KEEP": "says to hold it",
                "UP": "octave", "DOWN": "octave"}.get(b)
        if b == "TRACKS":                               # latch: twice; let go: once; once on SOUND: the hint
            if face == "SET":
                self.use("TRACKS", "back to the SOUND face")
                self.face, self.last = "SOUND", (None, 0)
            elif double:
                self.use("TRACKS", "latch the SET face")
                self.face = "SET"
            else:
                self.use("TRACKS", "says to tap it twice")
            return
        if mean is None:
            return self.miss("%s tapped" % b)
        self.use("UP / DOWN" if b in ("UP", "DOWN") else b, mean)

    def use(self, control, meaning):
        for i, r in enumerate(self.rows):
            if r["control"] == control and r["meaning"] == meaning:
                self.used[i] = self.used.get(i, 0) + 1
                return
        self.miss("%s: %s (not in the table)" % (control, meaning))

    def miss(self, what):
        self.unmatched[what] = self.unmatched.get(what, 0) + 1

    def report(self):
        lines = ["Vocabulary: %d of the grammar's %d rows (docs/ux/PLAN.md section 3)" % (len(self.used), len(self.rows))]
        for i in sorted(self.used):
            r = self.rows[i]
            lines.append("- %s%s, %s: %s (%d)" % (r["control"], " + " + r["with"] if r["with"] else "", r["form"],
                                                 r["meaning"], self.used[i]))
        if self.unmatched:
            lines.append("Unmatched (a gesture the table doesn't name):")
            lines += ["- %s (%d)" % kv for kv in sorted(self.unmatched.items())]
        return "\n".join(lines)


def test():
    t = [0.0]
    v = Vocab(clock=lambda: t[0])

    def tap(b, gap=1.0):
        v.down(b), v.up(b)
        t[0] += gap
    tap("FILTER"), tap("FILTER")                        # focus VOICE, its next page
    v.turn("TYPE"), tap("OK")                           # SELECT (an empty stage: a module chosen, loaded)
    v.down("TRACKS"), v.down("ARPSEQ"), v.up("ARPSEQ"), v.up("TRACKS")   # button 5 + TRACKS: focus T5
    v.down("TRACKS"), v.key(5), v.up("TRACKS")          # black 1 (key 5) + TRACKS: T1's mute, on the grid
    v.down("KEEP"), v.key(6), v.up("KEEP")             # black 6 (controls.h 6): keep a state
    t[0] += 1
    v.down("TRACKS"), v.key(6), t.__setitem__(0, t[0] + 0.1), v.key(6), v.up("TRACKS")   # state now
    tap("TRACKS")                                       # once: the hint
    tap("TRACKS", 0.1), tap("TRACKS")                   # twice: SET latched
    tap("OSCILLATOR"), v.key(5)                         # SET: button 1 picks T1, black 1 its mute
    v.turn("2")                                         # a level
    tap("TRACKS")                                       # once: SOUND
    v.down("TRACKS"), v.down("OK"), v.up("OK"), v.up("TRACKS")  # the set
    v.down("TRACKS"), v.down("NO"), v.up("NO"), v.up("TRACKS")  # BACK
    v.down("NO"), t.__setitem__(0, t[0] + 0.5), v.up("NO")      # the wipe
    v.down("PLAY"), v.turn("1"), v.up("PLAY")           # tempo
    v.keys = 3
    tap("OK")                                           # latch
    v.keys = 0
    v.notes([0, 5])
    v.down("REC"), v.turn("TYPE"), v.up("REC")          # a gesture the table doesn't have
    want = {"focus the stage", "the focused one again: its next page", "the focused stage's pages (empty: its module, OK loads)",
            "yes; else all that waits, now; else let the latch go", "focus that track", "low five: that track's mute, on the grid",
            "middle five: keep a state there", "middle five: a state, on the grid", "middle five: the state now", "says to tap it twice",
            "latch the SET face", "focus that track (latched: as with TRACKS held)", "the grid, as with TRACKS held (low: mutes)",
            "back to the SOUND face", "the set: in (on SONG page 1), or out", "levels of tracks 2-5", "BACK: the last destructive act undone (again: redone)",
            "wipe what passes while held", "the tempo", "latch the keys held", "notes"}
    got = {v.rows[i]["meaning"] for i in v.used}
    print(v.report())
    assert got == want, (sorted(got - want), sorted(want - got))
    assert list(v.unmatched) == ["TYPE turned with REC held"], v.unmatched
    print("vocab: PASS")


if __name__ == "__main__":
    if sys.argv[1:] == ["--test"]:
        test()
    else:
        print(__doc__)
