#!/usr/bin/env python3
"""Shuttle's grammar on the real unit (docs/ux/PLAN.md): the SET face, the targets on the black
keys, mutes, states and scenes on the grid, the set, driven over lab and read back from the
console rows. Shuttle must be running. It starts a new song (every track given wavetable: an
empty track isn't muted by a tap); --here walks the song loaded instead. Plays no notes; KEEP alone is never pressed, so nothing
is written to the disk. LEDs can't be read over lab: look at them.

    lab_tracks.py                   the whole walkthrough, a line per check
    lab_tracks.py --shots DIR       and screenshots of the scope, a waiting mute, a stored scene
    lab_tracks.py --here            on the song loaded (only its empty tracks filled)

One open port throughout: a double tap is 0.4 s, too short for a new process per press.
"""
import argparse
import os
import re
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import lab                                              # noqa: E402
import sendapp                                          # noqa: E402
from lab import BUTTONS, ENCODERS, EV_BTN_DOWN, EV_BTN_UP, EV_ENC, EV_KEY_DOWN, EV_KEY_UP, SHUTTLE  # noqa: E402

TRACK = ["OSCILLATOR", "ENVELOPE", "FILTER", "EFFECTS", "ARPSEQ"]   # buttons, as Shuttle's stages
BAR_LEN = 2.0                                           # 120 BPM, 4/4 (clean() sets them from the song's tempo)
BAR = 2.2                                               # a bar and a margin
DOUBLE = 0.55                                           # past the double tap
LAST_ROW = 16                                           # the console's last row: (320 - CON_Y0) / 18 - 1


def white(n):                                           # white key n, 1-22, as controls.h numbers it
    w = n - 1
    return 8 * (w % 5) + w // 5


def black(n):                                           # black key n, 1-15 as controls.h numbers it
    b = n - 1
    return 8 * (b % 5) + 5 + b // 5


# The targets are the black keys with TRACKS held (PLAN 2.2): three rows of five. The tracks are
# picked by their buttons (TRACKS held + a tap: the focus; the focused one: the set).
def track_key(n):                                       # 1-5: that track's mute
    return black(n)


def state_key(n):                                       # 1-5: the focused track's states
    return black(5 + n)


def scene_key(n):                                       # 1-5: the set's scenes
    return black(10 + n)


GRIDS = ("now", "beat", "bar", "2 bars", "4 bars")      # the set's MIX, its first page, encoder 4


class Unit:
    def __init__(self, port):
        self.port = port
        self.fails = []
        self.checks = 0

    @staticmethod
    def button(b):                                      # the grammar's names; the stages by theirs
        if b in SHUTTLE:
            return BUTTONS[SHUTTLE[b]]
        if b in TRACK:
            return BUTTONS[b]
        raise SystemExit("lab_tracks: %s is not a button of Shuttle's grammar" % b)

    def down(self, b):
        lab.event(self.port, EV_BTN_DOWN, self.button(b))

    def up(self, b):
        lab.event(self.port, EV_BTN_UP, self.button(b))

    def tap(self, b, hold=0.03):
        self.down(b), time.sleep(hold), self.up(b), time.sleep(0.03)

    def key(self, k, hold=0.03):
        lab.event(self.port, EV_KEY_DOWN, k), time.sleep(hold)
        lab.event(self.port, EV_KEY_UP, k), time.sleep(0.03)

    def turn(self, e, n):
        for _ in range(abs(n)):
            lab.event(self.port, EV_ENC, ENCODERS[e], 1 if n > 0 else -1)
            time.sleep(0.02)

    def store(self, k):
        """KEEP + a state or scene key: stored, in memory only."""
        self.down("KEEP"), time.sleep(0.05)
        self.key(k)
        time.sleep(0.05), self.up("KEEP"), time.sleep(0.05)

    def scoped(self, fn):
        """fn with TRACKS held: the other face, the black keys targets."""
        self.down("TRACKS"), time.sleep(0.05)
        fn()
        time.sleep(0.05), self.up("TRACKS"), time.sleep(0.05)

    def set_door(self):
        """TRACKS + OK: into the set, or out of it (B1, the owner 2026-12-01)."""
        self.scoped(lambda: self.tap("OK"))
        time.sleep(0.2)

    def grid(self, name):
        """The launch grid, on the set's SONG (its first page, encoder 4; the set opens there): a
        detent at a time, read back."""
        self.set_door(), time.sleep(0.3)
        want = GRIDS.index(name)
        for _ in range(12):
            row = self.rows().get(10, "")
            have = next((i for i in range(4, -1, -1) if row.rstrip().endswith(" " + GRIDS[i])), None)
            if have == want:
                break
            self.turn("4", 1 if have is None or have < want else -1), time.sleep(0.15)
        self.set_door(), time.sleep(0.3)
        return have == want

    def latch(self):
        """The other face: SET latched by TRACKS twice quickly, SOUND again by one tap (A4)."""
        was = self.state()["scope"]
        if not was:
            self.tap("TRACKS"), time.sleep(0.1)
        self.tap("TRACKS"), time.sleep(DOUBLE)
        self.settle(lambda s: s["scope"] != was)

    def settle(self, ok, t=1.0):
        """The state once ok(state), or the last read after t s. Under load the console's rows
        are written in pieces, in the idle time, so one row can lag another (a status line already
        saying T3 beside a focus still 1): an action's effect is read when it shows, not at once."""
        end = time.time() + t
        s = self.state()
        while not ok(s) and time.time() < end:
            s = self.state()
        return s

    def rows(self):
        time.sleep(0.12)                                # the console follows the screen
        while self.port.reply(0.01) is not None:        # rows left from a read cut short
            pass
        lab.cmd(self.port, 0x12)
        rows = {}
        while True:
            # The unit sends a row a pass; under load (50 %+) two rows can be more than 0.1 s
            # apart, and a read that ended there took the rest as the next read's rows (row 0
            # missing). So wait for the last row, up to 0.5 s between rows.
            r = self.port.reply(0.5)
            if r is None:
                return rows
            if r[0] == 0x52:
                rows[r[1]] = r[2:].decode("ascii", "replace").rstrip()
                if r[1] == LAST_ROW:
                    # The old read always ended on a 0.1 s silence, and the gestures were timed
                    # with it: without it a MENU let go and latch()'s double tap fell in one
                    # double-tap window (8 checks failed).
                    time.sleep(0.1)
                    return rows

    def state(self):
        # A read can come back without a row (row 0 lost once at 26 %, 2026-11-16, perf_check's
        # page_lates: a message dropped, not Shuttle's state): read again, twice at most, and
        # say so, so a loss that comes back often is seen.
        for attempt in range(3):
            r = self.rows()
            m = re.search(r"oct ([+-]\d+) tr ([+-]\d+) *v\d+ T(\d)(S?) m(\d{5})( set)?", r.get(12, ""))
            h = re.match(r"(\S+?)\*? ([\d.]+) (PLAY|STOP) St(\d+) (?:cpu )?\d+% late (\d+)", r.get(0, ""))
            if m and h:
                break
            print("(console read without row %s: again)" % ("0" if not h else "12"), flush=True)
        else:
            raise SystemExit("can't read the console: %r / %r" % (r.get(0), r.get(12)))
        return dict(oct=int(m[1]), trans=int(m[2]), focus=int(m[3]), scope=bool(m[4]), mutes=m[5], in_set=bool(m[6]),
                    patch=h[1],                         # (the song's short form: FaWi)
                    bpm=float(h[2]), running=h[3] == "PLAY", late=int(h[5]), state=int(h[4]),
                    msg=r.get(14, ""))

    def find_bar(self):
        """Mark a bar: mute T5 on the grid and watch it land. The grid must be "bar", playing."""
        s = self.state()
        self.scoped(lambda: self.key(track_key(5)))
        end = time.time() + 2 * BAR
        was = s["mutes"][4]
        while time.time() < end and self.state()["mutes"][4] == was:
            pass
        self.bar = time.time() - 0.05
        time.sleep(0.3)
        self.scoped(lambda: (self.key(track_key(5)), self.key(track_key(5))))   # back at once

    def gap(self):
        """Past the double tap, and early in a bar: a change tapped now waits for the next one."""
        time.sleep(DOUBLE)
        time.sleep((0.3 - (time.time() - self.bar)) % BAR_LEN)

    def check(self, name, ok, seen=""):
        self.checks += 1
        late = ""
        if os.environ.get("LAB_LATE"):         # where the late blocks come: the count at each check
            try:
                late = "   (late %d)" % self.state()["late"]
            except SystemExit:
                late = "   (late ?)"
        print("%-4s %s%s%s" % ("ok" if ok else "BAD", name, "" if ok else "   [%s]" % (seen,), late), flush=True)
        if not ok:
            self.fails.append(name)


def fill(u, port, new=True):
    """A known song: a new one (the set's SONG, TYPE to `a new song`, OK; OK again if it asks), as
    the walk's states, scenes and load depend on the song (a dense set's scenes asked before a store,
    its load cut voices, 2026-11-23). A track with nothing on it isn't muted by a tap (it says how
    to work on it), so each empty one gets wavetable (silent with no notes, 0.4 % of a block).
    new=False (--here): the song loaded, only its empty tracks filled."""
    import perform                                      # (it imports this file: here, not at the top)
    p = perform.Player(port)
    if new:
        if u.state()["running"]:
            u.tap("PLAY"), time.sleep(0.3)
        p.stage("SET"), p.tap(perform.SET_STAGE["SONG"]), time.sleep(0.3)
        for _ in range(120):
            if "a new song" in u.rows().get(14, ""):
                break
            p.turn("TYPE", -1), time.sleep(0.1)
        p.tap("OK"), time.sleep(1.0)
        if "unsaved" in u.rows().get(14, ""):
            p.tap("OK"), time.sleep(1.0)
        if "a new song" not in u.rows().get(14, ""):
            raise SystemExit("no new song: %s" % u.rows().get(14, ""))
        p.out_of_set(), time.sleep(0.3)
    if u.state()["in_set"]:
        u.set_door(), time.sleep(0.3)
    for t in range(1, 6):
        if u.state()["focus"] != t:         # (the focused one's key again: the set)
            u.scoped(lambda: u.tap(TRACK[t - 1]))
            time.sleep(0.3)
        r = u.rows()
        if all(r.get(i, "").split()[-1:] == ["-"] for i in (1, 2, 3)):
            p.load("VOICE", "wavetable")
            print("     T%d was empty: wavetable on its VOICE" % t, flush=True)
    u.scoped(lambda: u.tap(TRACK[0]))   # (T5 focused: T1's key isn't the set's)
    time.sleep(0.3)


def clean(u):
    """A known start: the SOUND face, playing, T1 focused, nothing muted, the grid on the bar."""
    global BAR_LEN, BAR
    BAR_LEN = 4 * 60.0 / u.state()["bpm"]               # the song's own (4/4), not 120 assumed
    BAR = BAR_LEN * 1.1
    if u.state()["scope"]:
        u.latch()
    if not u.state()["running"]:
        u.tap("PLAY"), time.sleep(0.2)
    u.grid("now")
    time.sleep(DOUBLE)
    s = u.state()
    for t in range(5):
        if s["mutes"][t] == "1":
            u.scoped(lambda: u.key(track_key(t + 1)))
            time.sleep(DOUBLE)
    if s["focus"] != 1:
        u.scoped(lambda: u.tap(TRACK[0]))
    u.grid("bar")
    time.sleep(DOUBLE)
    u.find_bar()


def scope(u):
    s = u.state()
    u.check("the SOUND face at rest", not s["scope"], s)
    u.down("TRACKS")
    s = u.settle(lambda s: s["scope"])
    u.check("TRACKS held: the SET face", s["scope"], s)
    u.turn("TYPE", 1), u.turn("TYPE", -1)               # used (T1's level, and back): no tap
    u.up("TRACKS")
    s = u.settle(lambda s: not s["scope"])
    u.check("TRACKS used and let go: SOUND again", not s["scope"], s)
    time.sleep(DOUBLE)
    u.tap("TRACKS"), time.sleep(DOUBLE)
    s = u.settle(lambda s: "twice" in s["msg"])
    u.check("TRACKS tapped once: only the hint, SOUND stays", not s["scope"] and "twice" in s["msg"], s)
    u.latch()
    s = u.state()
    u.check("TRACKS twice: SET latched", s["scope"], s)
    u.latch()
    s = u.state()
    u.check("TRACKS tapped once: SOUND", not s["scope"], s)


def focus(u):
    for n in (2, 3, 4, 5, 1):
        u.scoped(lambda: u.tap(TRACK[n - 1]))
        s = u.settle(lambda s: s["focus"] == n)
        u.check("TRACKS + button %d: focus T%d" % (n, n), s["focus"] == n, s)
    u.latch()                                           # latched: TRACKS held without holding it (A4)
    u.tap(TRACK[2])
    s = u.settle(lambda s: s["focus"] == 3)
    u.check("SET latched: button 3 alone focuses T3", s["focus"] == 3, s)
    m = u.state()["mutes"][2]
    u.key(track_key(3)), u.key(track_key(3))            # (a double tap: now, playing or not)
    s = u.settle(lambda s: s["mutes"][2] != m)
    u.check("SET latched: black 3 alone is T3's mute", s["mutes"][2] != m, s)
    time.sleep(DOUBLE)
    u.key(track_key(3)), u.key(track_key(3))
    s = u.settle(lambda s: s["mutes"][2] == m)
    u.check("and again: back", s["mutes"][2] == m, s)
    u.scoped(lambda: u.tap(TRACK[0]))               # (TRACKS held on SET: the same)
    s = u.settle(lambda s: s["focus"] == 1)
    u.check("SET: TRACKS + button 1 focuses T1", s["focus"] == 1, s)
    u.latch()


def the_set(u):
    """TRACKS + OK: the set (2.6, B1); its SONG names the song; again: back. The focused track's
    button only says its name."""
    a = u.state()
    u.scoped(lambda: u.tap(TRACK[a["focus"] - 1]))
    s = u.settle(lambda s: s["msg"].startswith("T%d " % a["focus"]))
    u.check("TRACKS + the focused track: its name, no set", "TYPE: songs" not in s["msg"] and "SELECT: songs" not in s["msg"] and s["msg"].startswith("T%d " % a["focus"]), s["msg"])
    u.set_door()
    s = u.state()
    u.check("TRACKS + OK: the set, SONG", "SELECT: songs" in s["msg"] or "TYPE: songs" in s["msg"] or "SONG" in s["msg"], s["msg"])
    u.set_door()
    s = u.state()
    u.check("again: out of the set, the focus kept", s["focus"] == a["focus"] and "TYPE: songs" not in s["msg"] and "SELECT: songs" not in s["msg"], s)


def grid(u):
    for name in "beat", "now", "2 bars", "4 bars", "bar":
        u.check("the set's SONG: the grid is %s" % name, u.grid(name), u.rows().get(10))


def mutes(u):
    u.gap()
    u.scoped(lambda: u.key(track_key(2)))
    s = u.state()
    u.check("playing: TRACKS + T2 waits", s["mutes"][1] == "0" and "at the grid" in s["msg"], s)
    time.sleep(BAR)
    s = u.state()
    u.check("the mute lands on the bar", s["mutes"][1] == "1", s)
    u.gap()
    u.scoped(lambda: u.key(track_key(2)))
    time.sleep(DOUBLE)
    u.scoped(lambda: u.key(track_key(2)))
    s = u.state()
    u.check("a slow second tap: still waits (D8)", "at the grid" in s["msg"], s["msg"])
    time.sleep(BAR)
    s = u.state()
    u.check("it lands: unmuted", s["mutes"][1] == "0", s)
    u.scoped(lambda: u.key(track_key(2)))       # (muted again for what follows)
    time.sleep(BAR)
    u.gap()
    u.scoped(lambda: (u.key(track_key(2)), u.key(track_key(2))))
    s = u.state()
    u.check("double tap: at once", s["mutes"][1] == "0", s)
    u.gap()
    u.scoped(lambda: u.key(track_key(3)))
    u.tap("OK")
    s = u.state()
    u.check("OK fires what waits", s["mutes"][2] == "1", s)
    u.gap()
    u.scoped(lambda: u.key(track_key(3)))
    u.tap("OK")
    u.gap()
    before = u.state()["mutes"]
    u.scoped(lambda: u.key(track_key(4)))
    u.down("NO"), time.sleep(0.05), u.tap("OK"), time.sleep(0.05), u.up("NO")
    s = u.settle(lambda s: "at the grid" not in s["msg"])
    u.check("NO + OK: the panic, nothing left waiting", s["mutes"][3] == before[3] and "at the grid" not in s["msg"], s)
    # the panic mutes the drones too (the review 2.5): on a song of drones, back as they were,
    # or the stopped checks below find T2 muted already (2026-11-14)
    for t in range(5):
        if before[t] == "0" and u.state()["mutes"][t] == "1":
            u.gap()
            u.scoped(lambda: (u.key(track_key(t + 1)), u.key(track_key(t + 1))))
    u.gap()
    u.scoped(lambda: u.key(track_key(4)))                   # NO: what waits called off
    u.tap("NO")
    s = u.state()
    u.check("NO: the waiting mute called off", "called off" in s["msg"], s["msg"])
    time.sleep(BAR)
    u.check("called off: T4 not muted", u.state()["mutes"][3] == "0", u.state())
    # the SET face latched: the low black keys are the tracks' mutes (A4)
    u.latch()
    u.gap()
    u.key(track_key(5))
    s = u.settle(lambda s: "at the grid" in s["msg"])
    u.check("SET: black 5 alone waits", s["mutes"][4] == "0" and "at the grid" in s["msg"], s)
    time.sleep(BAR)
    s = u.state()
    u.check("SET: lands on the bar", s["mutes"][4] == "1", s)
    u.gap()
    u.key(track_key(5)), u.key(track_key(5))
    u.latch()
    s = u.state()
    u.check("SET: double tap back", s["mutes"][4] == "0", s)
    # stopped: at once
    time.sleep(DOUBLE)
    u.tap("PLAY")
    s = u.state()
    u.check("PLAY stops", not s["running"], s)
    time.sleep(DOUBLE)
    u.scoped(lambda: u.key(track_key(2)))
    s = u.state()
    u.check("stopped: a mute lands at once", s["mutes"][1] == "1", s)
    time.sleep(DOUBLE)
    u.scoped(lambda: u.key(track_key(2)))
    s = u.state()
    u.check("stopped: back at once", s["mutes"][1] == "0", s)
    u.tap("PLAY")
    time.sleep(0.3)
    s = u.state()
    u.check("PLAY plays", s["running"], s)
    time.sleep(DOUBLE)
    u.find_bar()                                        # the stop moved the bars


def encoders(u):
    """The SET face's knobs: the five tracks' levels (TYPE T1, 1-4 T2-T5)."""
    for e, name in ("TYPE", "t1 level"), ("1", "t2 level"), ("2", "t3 level"), ("3", "t4 level"), ("4", "t5 level"):
        before = u.state()["msg"]
        u.scoped(lambda: (u.turn(e, 2), u.turn(e, -2)))
        s = u.state()
        u.check("SET, encoder %s: %s" % (e, name), name in s["msg"].lower() and s["msg"] != before, s["msg"])


def sound(u):
    """SET: a track held + 1-4, its sound (VOICE's first page); the focus stays, nothing muted."""
    a = u.state()
    def go():
        u.down(TRACK[1]), time.sleep(0.05), u.turn("1", 2), u.turn("1", -2), time.sleep(0.05), u.up(TRACK[1])
    u.scoped(go)
    s = u.state()
    u.check("SET, T2 held + encoder 1: T2's sound, focus stays", s["focus"] == a["focus"], s)
    time.sleep(BAR)
    s = u.state()
    u.check("held to turn: not muted", s["mutes"] == a["mutes"], s)
    u.gap()


def transpose(u):
    a = u.state()
    u.tap("UP")
    b = u.state()
    u.tap("DOWN")
    u.check("UP: an octave", (b["oct"] - a["oct"], b["trans"] - a["trans"]) == (1, 0), (a, b))
    u.scoped(lambda: u.tap("UP"))
    b = u.state()
    u.scoped(lambda: u.tap("DOWN"))
    u.check("TRACKS + UP: a semitone", (b["oct"] - a["oct"], b["trans"] - a["trans"]) == (0, 1), (a, b))
    u.scoped(lambda: u.tap(TRACK[1]))
    t2 = u.state()
    u.scoped(lambda: u.tap("UP"))
    t2b = u.state()
    u.scoped(lambda: u.tap("DOWN"))
    u.scoped(lambda: u.tap(TRACK[0]))
    t1 = u.state()
    u.check("per track: T2's transpose left T1's alone",
            (t2b["oct"], t2b["trans"]) != (t2["oct"], t2["trans"]) and (t1["oct"], t1["trans"]) == (a["oct"], a["trans"]),
            (t1, t2b))


def states(u, shots):
    store = u.store
    store(state_key(1))
    s = u.state()
    u.check("KEEP + black 6: state 1 stored", "state 1 stored" in s["msg"], s["msg"])
    store(state_key(2))
    s = u.state()
    u.check("KEEP + black 7: state 2 stored", "state 2 stored" in s["msg"], s["msg"])
    u.gap()
    u.scoped(lambda: u.key(state_key(1)))
    s = u.state()
    u.check("TRACKS + black 6: state 1 waits for the bar", "at the grid" in s["msg"], s["msg"])
    time.sleep(BAR)
    s = u.state()
    u.check("state 1 landed", s["state"] == 1, s)
    u.gap()
    u.scoped(lambda: (u.key(state_key(2)), u.key(state_key(2))))
    s = u.state()
    u.check("double tap: state 2 at once", s["state"] == 2, s)
    u.gap()
    store(scene_key(1))
    s = u.state()
    u.check("KEEP + black 11: scene 1 stored", "scene 1 stored" in s["msg"], s["msg"])
    if shots:
        lab.shot(u.port, os.path.join(shots, "scene-stored.png"))
    u.gap()
    u.scoped(lambda: u.key(scene_key(5)))
    s = u.state()
    u.check("TRACKS + black 15, empty: says so", "empty" in s["msg"], s["msg"])
    u.gap()
    u.scoped(lambda: u.key(state_key(1)))
    time.sleep(BAR)
    u.scoped(lambda: u.key(scene_key(1)))
    s = u.state()
    u.check("TRACKS + black 11: scene waits", "at the grid" in s["msg"], s["msg"])
    time.sleep(BAR)
    s = u.state()
    u.check("the scene brings T1's state back", s["state"] == 2, s)
    u.gap()
    u.scoped(lambda: u.key(state_key(1)))
    time.sleep(BAR)
    u.scoped(lambda: (u.key(scene_key(1)), u.key(scene_key(1))))
    s = u.state()
    u.check("double tap: the scene at once", s["state"] == 2, s)
    u.gap()


def group(u):
    time.sleep(DOUBLE)
    a = u.state()
    def g():
        u.down(TRACK[0]), time.sleep(0.05)
        u.tap(TRACK[1]), time.sleep(0.05)
        u.up(TRACK[0]), time.sleep(0.03)
    u.scoped(g)
    s = u.state()
    u.check("TRACKS, hold button 1, tap button 2: a key group, no mute", "T1+T2" in s["msg"] and s["mutes"] == a["mutes"], s)
    print("     (group said: %r)" % s["msg"])
    time.sleep(DOUBLE)
    u.scoped(lambda: u.tap(TRACK[0]))               # a focus ends the group (the focused one: no set)
    s = u.state()
    u.check("TRACKS + button 1: the group let go, focus T1", s["focus"] == 1 and "follow the focus" in s["msg"], s)
    time.sleep(DOUBLE)


def relaunch(u):
    u.gap()
    def r():
        u.down(TRACK[0]), time.sleep(0.05), u.tap("PLAY"), time.sleep(0.05), u.up(TRACK[0])
    u.scoped(r)
    s = u.state()
    u.check("SET, T1 held + PLAY: relaunch waits", "relaunch" in s["msg"].lower() or "at the grid" in s["msg"], s["msg"])
    time.sleep(BAR)
    s = u.state()
    u.check("relaunched on the bar", "relaunched" in s["msg"], s["msg"])
    r2 = u.rows()
    u.check("relaunch kept the clock running", s["running"], r2.get(0))


def main(argv=None, port=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--shots")
    ap.add_argument("--dev")
    ap.add_argument("--here", action="store_true", help="walk the song loaded (its empty tracks filled), not a new one")
    a = ap.parse_args(argv)
    if port is None:                        # (tests/unit/grammar.py passes the suite's)
        port = sendapp.Port(a.dev or sendapp.find_device())
    u = Unit(port)
    if a.shots:
        os.makedirs(a.shots, exist_ok=True)
    start = u.state()
    print("start: %s" % start)
    fill(u, port, not a.here)
    clean(u)
    late0 = u.state()["late"]
    scope(u), focus(u), the_set(u), grid(u), mutes(u), encoders(u), sound(u), transpose(u), states(u, a.shots)
    group(u), relaunch(u)
    late1 = u.state()["late"]
    u.check("no late blocks in the whole walk", late1 == late0, "%d -> %d" % (late0, late1))
    clean(u)
    if not start["running"] and u.state()["running"]:   # leave the transport as it was
        u.tap("PLAY"), time.sleep(0.2)
    print("%d checks, %d bad" % (u.checks, len(u.fails)))
    for f in u.fails:
        print("  BAD: " + f)
    return 1 if u.fails else 0


if __name__ == "__main__":
    sys.exit(main())
