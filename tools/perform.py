#!/usr/bin/env python3
"""A performance driven on the real unit, from the panel only, as docs/TUTORIAL.md tells it:
each step is what a player does, read back from the console rows as a player reads the
screen. Records the line out (inputs 1-2 only, tools/listen.py) and keeps a log of when
each step and screenshot happened, so tools can line the two up. Nothing is saved.

    perform.py --out DIR [--seconds N] [--video]
"""
import argparse
import json
import os
import re
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import lab                                              # noqa: E402
import lab_tracks                                       # noqa: E402
import sendapp                                          # noqa: E402
import vocab                                            # noqa: E402
from lab import EV_KEY_DOWN, EV_KEY_UP                  # noqa: E402

STAGE = {"SOURCE": "OSCILLATOR", "MFX": "ENVELOPE", "VOICE": "FILTER", "INSERT": "EFFECTS", "MIX": "ARPSEQ"}
SET_STAGE = {"SONG": "OSCILLATOR", "SEND A": "ENVELOPE", "SEND B": "FILTER", "INSERT": "EFFECTS", "MIX": "ARPSEQ"}
# --gm: the same performance on modules/gm alone, every track a General MIDI program (0-127, the
# kit, program 128, on T1) from the font sent with tools/sendfont.py.
GM = {"drums": ("Drum kit", None), "acid": ("Synth Bass 1", 38), "wavetable": ("Warm Pad", 89),
      "polysaw": ("Saw Lead", 81), "fm2": ("Vibraphone", 11)}
# The lead's and the bells' engines: the curated set's (docs/CURATION.md), or take 4's with --take4.
LEAD, BELLS = "pluck", "mallet"
BAR = 2.0                                               # 120 BPM, 4/4
SLOW = 0.14                                             # under 10 detents a second: the finest step
ROW = re.compile(r"\s*(\d+)?\s*([1-4]) (.+?)\s{2,}(\S.*)$")


def semi_keys():
    """semitone above C3 -> key number, as ui_key_semitone() reads them."""
    m = {}
    for k in range(40):
        r, c = k // 8, k % 8
        if c < 5:
            i = 5 * c + r
            m[12 * (i // 7) + (0, 2, 4, 5, 7, 9, 11)[i % 7]] = k
        else:
            j = 5 * (c - 5) + r
            m[12 * (j // 5) + (1, 3, 6, 8, 10)[j % 5]] = k
    return m


KEYS = semi_keys()


class Player(lab_tracks.Unit):
    def __init__(self, port, out=None):
        super().__init__(port)
        self.out, self.t0, self.log, self.nshot, self.bar0 = out, time.time(), [], 0, 0.0
        self.gm, self.video, self.in_set = False, None, False
        self.cost, self.quiet, self.looked, self.turning, self.knob = self.zero(), False, False, None, None
        self.vocab = vocab.Vocab()                      # the rows of the grammar the run uses
        self.held_now = {}                              # buttons down: True once something was done with it

    # What each step asks of a person, not of the script: presses (a button or key down; the notes
    # played in time are music and go round this), holds (a button kept down while others are
    # pressed: a chord of the hands to remember), turns and their detents, and reads (each look at
    # the screen the script needed to know where it was: a person needs them too). A turn is a
    # gesture: one knob, one way, no press between; its detents are kept (`turns`) for the grips
    # they take, a reach when the hand comes from elsewhere, a landing when it turns back.
    @staticmethod
    def zero():
        return {"press": 0, "hold": 0, "turn": 0, "detent": 0, "read": 0, "reach": 0, "land": 0, "turns": []}

    def chord(self):
        """a press, key or turn with a button held: a hold, once each time that button is held
        (every held gesture, not only TRACKS and KEEP's: the review 2026-11-19 found peeks, bypass,
        NO + a target and PLAY + a turn billed as bare presses)"""
        for h, used in self.held_now.items():
            if not used:
                self.cost["hold"] += 1
                self.held_now[h] = True

    def down(self, b):
        self.chord()
        self.held_now[b] = False
        self.cost["press"] += 1
        self.looked, self.turning, self.knob = False, None, None
        self.vocab.down(b)
        super().down(b)

    def up(self, b):
        self.held_now.pop(b, None)
        self.vocab.up(b)
        super().up(b)

    def key(self, k, hold=0.03):
        self.chord()
        self.cost["press"] += 1
        self.looked, self.turning, self.knob = False, None, None
        self.vocab.key(k)
        super().key(k, hold)

    def notes_down(self, ks):
        """keys played as music: not presses to count, but the note rows of the vocabulary"""
        self.vocab.notes(ks)
        self.vocab.keys += len(ks)
        for k in ks:
            lab.event(self.port, EV_KEY_DOWN, k)

    def notes_up(self, ks):
        self.vocab.keys -= len(ks)
        for k in ks:
            lab.event(self.port, EV_KEY_UP, k)

    def turn(self, e, n):
        if n:
            self.chord()
            c = self.cost
            if (e, n > 0) != self.turning:          # the same knob on the same way: one turn
                c["turn"] += 1
                c["turns"].append(0)
                if self.knob != e:
                    c["reach"] += 1
                elif self.turning is not None:      # the same knob back: past it, a landing
                    c["land"] += 1
            self.turning, self.knob = (e, n > 0), e
            c["detent"] += abs(n)
            c["turns"][-1] += abs(n)
            self.vocab.turn(e)
        super().turn(e, n)


    def rows(self):
        if not self.quiet and not self.looked:
            self.cost["read"] += 1
            self.looked = True
        return super().rows()

    def close_step(self):
        """the cost so far goes to the last step said"""
        for e in reversed(self.log):
            if "step" in e:
                e["cost"] = self.cost
                break
        self.cost = self.zero()

    def say(self, text):
        self.close_step()
        if self.gm:
            for name, (shown, _) in GM.items():
                text = text.replace("VOICE " + name, "VOICE gm, " + shown)
        t = time.time() - self.t0
        self.log.append({"t": round(t, 2), "step": text})
        self.quiet = True
        r = self.rows().get(0, "")
        self.quiet = False
        m = re.search(r"(\d+)% late (\d+)", r)
        if m:
            self.log[-1]["cpu"], self.log[-1]["late"] = int(m.group(1)), int(m.group(2))
        print("%6.1f  %s  [%s]" % (t, text, m.group(0) if m else "?"), flush=True)

    def shot(self, why=""):
        if not self.out or self.video:
            return
        self.nshot += 1
        name = "shot-%03d.png" % self.nshot
        a = time.time() - self.t0
        lab.shot(self.port, os.path.join(self.out, name))
        b = time.time() - self.t0
        self.log.append({"t": round((a + b) / 2, 2), "start": round(a, 2), "end": round(b, 2), "shot": name, "why": why})

    def cells(self):
        """the four parameters on screen: name -> (encoder, value text)"""
        out = {}
        r = self.rows()
        for n in (7, 8, 9, 10):
            m = ROW.match(r.get(n, ""))
            if m:
                out[m.group(3)] = (m.group(2), m.group(4).strip())
        return out

    def into_set(self):
        """TRACKS + OK: the set (PLAN 2.6, B1), its five stages on the buttons."""
        if not self.state()["in_set"]:      # (the lab row says it: " set")
            self.set_door()
        self.in_set = True

    def out_of_set(self):
        if self.state()["in_set"]:
            self.set_door()
        self.in_set = False

    def stage(self, s):
        if s == "SEND":                 # the set's SEND A, for every track
            self.into_set()
            self.tap(SET_STAGE["SEND A"])
        elif s == "SET":                # the set: SONG, the sends, INSERT, MIX (PLAN 2.6)
            self.into_set()
        else:
            self.out_of_set()
            self.tap(STAGE[s])
        time.sleep(0.15)

    def load(self, s, name):
        """focus a stage, hold it and turn SELECT (the lab's "TYPE") to the module, let go: it
        loads (D34; on an empty stage too). Not found: NO, then let go, so nothing loads."""
        self.stage(s)
        row = {"SOURCE": 1, "MFX": 2, "VOICE": 3, "INSERT": 4, "SEND": 6}[s]
        btn = SET_STAGE["SEND A"] if s == "SEND" else STAGE[s]
        self.down(btn)
        for d, most in (1, 24), (-1, 48):
            for _ in range(most):
                self.turn("TYPE", d)
                time.sleep(SLOW)
                words = self.rows().get(row, "").split()
                if name in words and "capture" not in words:    # (not "capture > seq": what was played)
                    self.up(btn)
                    time.sleep(0.3)
                    return
        self.tap("NO"), self.up(btn)
        raise SystemExit("no %s in %s's SELECT list" % (name, s))

    def in_list(self, name, seen=None):
        """on a MIX's list page (PLAN 4.3) its lines are reached by TYPE, the one under encoder 1
        shown as cell 1: from the top down to the name, or None. Stops at the list's end (the line
        no longer changes); `seen` holds the lists already walked in this search (by their top
        line), so a page tapped round again is not walked again (it cost 700 detents a search)."""
        c = self.cells()
        if not c or "level" in c:           # MIX's knob page (the list is a MIX's other page; the
            return None                     # set's MIX is only its list). Since 2026-11-27 a list
        if name in c:                       # shows four lines: encoder 1's and the three below
            return c
        self.turn("TYPE", -40), time.sleep(0.2)
        top = next(iter(self.cells()), None)
        if seen is not None:
            if top in seen:
                return None
            seen.add(top)
        last = None
        for _ in range(40):
            c = self.cells()
            if name in c:
                return c
            line = next(iter(c), None)
            if line == last:
                break
            last = line
            self.turn("TYPE", 1), time.sleep(SLOW)
            self.looked = False             # a person reads each line passed, not once a turn
        return None

    def find(self, s, name):
        if s.startswith("SET"):         # the set: MIX, SONG, INSERT (or the one named: "SET SONG"),
            self.stage("SET")           # each tapped again round its pages
            seen = set()
            for st in s.split()[1:] or ("MIX", "SONG", "INSERT"):
                for _ in range(9):
                    self.tap(SET_STAGE[st])
                    time.sleep(0.15)
                    c = self.cells()
                    if name in c:
                        return c
                    if "part" in c:     # INSERT's dynamics: a pick page, encoder 1 the part
                        c = self.in_parts(name, c)
                        if c:
                            return c
                        continue
                    c = self.in_list(name, seen) if st == "MIX" else None
                    if c:
                        return c
            raise SystemExit("no %s on the set's pages" % name)
        c = self.cells()
        seen = set()
        for _ in range(16):
            if name in c:
                return c
            if s == "MIX":
                l = self.in_list(name, seen)
                if l:
                    return l
            self.tap(SET_STAGE["SEND A"] if s == "SEND" else STAGE[s])     # (a send: SEND A again pages it)
            time.sleep(0.15)
            c = self.cells()
        raise SystemExit("no %s on %s's pages: %s" % (name, s, c))

    def in_parts(self, name, c):
        """a pick page (the set's dynamics): from its first part, each in turn till name shows"""
        e = c["part"][0]
        for _ in range(6):
            self.turn(e, -1)
            time.sleep(SLOW)
        for _ in range(6):
            c = self.cells()
            if name in c:
                return c
            self.turn(e, 1)
            time.sleep(0.3)
            self.looked = False             # (each part read, as a list's lines)
        return None

    def set(self, s, name, want, tol=None, first=1):
        """the parameter to a value (a number) or a word, watching it as one does."""
        c = self.find(s, name)
        e = c[name][0]
        if isinstance(want, str):
            # Each detent's word waited for before the next: at 70 % the screen's text copy can be
            # a few tenths late, and read at once it showed the old word, so another detent went
            # past the one wanted ("mode never showed dub", perf_check, 2026-11-12). Twice no
            # change after a detent: the end of the list, the other way.
            for d, most in (first, 40), (-first, 80):
                still = 0
                for _ in range(most):
                    was = self.cells()[name][1]
                    if was == want:
                        return
                    self.turn(e, d)
                    time.sleep(SLOW)
                    t = time.time()
                    while self.cells().get(name, (0, was))[1] == was and time.time() - t < 1.0:
                        time.sleep(0.05)
                    still = still + 1 if self.cells().get(name, (0, was))[1] == was else 0
                    if os.environ.get("SET_DEBUG"):
                        print("     set %s: %+d  %s -> %s" % (name, d, was, self.cells()), flush=True)
                    if still >= 2:
                        break
            raise SystemExit("%s never showed %s" % (name, want))
        # As a hand does: a grip at a time (half a turn, 10 detents, fast: the encoders read it as
        # fast), while the target is more than a grip away; then single slow detents to land on it,
        # back and forth if it went past.
        def now():
            try:
                return float(self.cells()[name][1].split()[0])
            except ValueError:                  # a word past the numbers (gm's Drum Kit, at the top)
                return None
        tol = tol if tol is not None else max(abs(want) * 0.02, 0.5)
        rate = None                             # value per detent, from the last turn
        for _ in range(120):
            v = now()
            if v is None:
                self.turn(e, -1)
                time.sleep(SLOW)
                continue
            d = want - v
            if abs(d) <= tol:
                return
            # a grip when far (or not known yet); nearer, a turn sized to what's left, as a hand
            # judges it from the last; the last one or two slow
            n = 10 if not rate else max(1, min(10, int(abs(d) / rate)))
            for _ in range(n):
                self.turn(e, 1 if d > 0 else -1)
            time.sleep(0.25 if n > 1 else SLOW)  # (the hand lets go)
            w = now()
            if w is not None and w != v:
                rate = abs(w - v) / n
        raise SystemExit("%s stuck away from %s" % (name, want))

    def play(self, notes, hold=0.15):
        """Step entry (PLAN 2.4): stopped, SOURCE's grid page (seq's step page), REC lit; from step 1
        a step each: a semitone above C3, a list of them a chord (written as its last key is let
        go), None a rest (encoder 1 moves past). REC again after: the keys only sound."""
        if self.state()["running"]:
            transport(self)
        self.stage("SOURCE")
        for _ in range(4):
            if "kind" in self.cells():
                break
            self.tap(STAGE["SOURCE"]), time.sleep(0.15)
        else:
            raise SystemExit("no step page on SOURCE: %s" % self.cells())
        self.set("SOURCE", "step", 1, tol=0.1)
        e = self.cells()["step"][0]
        self.tap("REC"), time.sleep(0.1)
        for n in notes:
            if n is None:
                self.turn(e, 1)
            else:
                ks = [KEYS[x] for x in (n if isinstance(n, list) else [n])]
                self.notes_down(ks)
                time.sleep(hold)
                self.notes_up(ks)
            time.sleep(0.1)
        self.tap("REC"), time.sleep(0.1)

    def focus(self, t):
        self.out_of_set()
        if self.state()["focus"] == t:  # (the focused track's key is the set's door)
            return
        self.scoped(lambda: self.tap(lab_tracks.TRACK[t - 1]))
        time.sleep(0.2)

    def track_tap(self, t):
        self.out_of_set()
        self.scoped(lambda: self.key(lab_tracks.track_key(t)))
        time.sleep(0.05)


def voice(u, name):
    if not u.gm:
        u.load("VOICE", name)
        return
    u.load("VOICE", "gm")
    # the knob shows the program numbered 1-128 with its name, then "Drum Kit" past 128
    if GM[name][1] is None:
        u.set("VOICE", "program", 128, tol=0.1)
        u.set("VOICE", "program", "Drum Kit")
    else:
        u.set("VOICE", "program", GM[name][1] + 1, tol=0.1)


def mix_track(u, level=None, send=None):
    """The focused track's MIX, its first page: encoders 1-4 its level, send A, send B, pan. A % is
    a slow detent's quarter."""
    u.stage("MIX")
    c = u.find("MIX", "send A")
    if send is not None:
        u.turn(c["send A"][0], send)
    if level is not None:
        u.turn(c["level"][0], -level)
    time.sleep(0.1)


def transport(u, hold=0.05):
    """PLAY: play, or stop (back to bar 1). The clock runs from the press (D24)."""
    u.down("PLAY")
    u.t_play = time.time()
    time.sleep(hold), u.up("PLAY")
    time.sleep(0.05)


def live(u, parts, start):
    """Play in time: parts is [(step of sixteen, semitone or [semitones])], each pass a bar, from the
    time `start`. Keys are held for most of a sixteenth, so the seq hears them where they fall."""
    for bar, part in enumerate(parts):
        for step, n in part:
            t = start + bar * BAR + step * BAR / 16
            time.sleep(max(0, t - time.time()))
            ks = [KEYS[x] for x in (n if isinstance(n, list) else [n])]
            u.notes_down(ks)
            time.sleep(0.06)
            u.notes_up(ks)


def at(t):
    """wait for the time t."""
    time.sleep(max(0, t - time.time()))


def next_bar(u):
    """the next bar line from the first downbeat, far enough on to get a hand there."""
    n = int((time.time() + 0.3 - u.bar0) / BAR) + 1
    return u.bar0 + n * BAR


def drums(u):
    u.say("The set's key first: A Aeolian, on SONG")
    u.set("SET SONG", "key", "A")
    u.set("SET SONG", "mode", "Aeol")
    u.say("T1: VOICE drums, SOURCE seq, REC: armed, the clock stopped and rewound")
    voice(u, "drums")
    u.load("SOURCE", "seq")
    if u.gm:                                # the kit's notes are its own: C2 the kick
        u.tap("DOWN")
    u.tap("REC")
    u.say("PLAY: a bar of count-in, then kick and snare; REC twice ends the take with its bar")
    transport(u)
    u.bar0 = u.t_play + BAR
    live(u, [[(0, 0), (4, 2), (8, 0), (11, 0), (12, 2)]], u.bar0)
    at(u.bar0 + BAR * 13.5 / 16), u.tap("REC"), u.tap("REC")   # (a double tap: no dub after it)
    u.say("REC + OK on the next bar: an overdub now, the hats; REC twice at its end")
    at(u.bar0 + BAR + 0.03), u.tap("REC"), u.tap("OK")
    live(u, [[(2, 6), (6, 6), (10, 6), (14, 6), (15, 6)]], u.bar0 + BAR)
    at(u.bar0 + BAR * 31.5 / 16), u.tap("REC"), u.tap("REC")   # (a double tap: the end, now)
    if u.gm:
        u.tap("UP")
    u.say("The send: the set's SEND A (TRACKS + OK), reverb, for every track")
    u.load("SEND", "reverb")
    mix_track(u, send=30)
    u.shot("drums")


def bass(u):
    u.say("T2: focus, VOICE acid, SOURCE seq, two octaves down")
    u.focus(2)
    voice(u, "acid")
    u.load("SOURCE", "seq")
    u.tap("DOWN"), u.tap("DOWN")
    u.say("T2: REC waits for the bar; the bass, in time over the drums; REC twice ends it with the bar")
    t = next_bar(u)
    if t - time.time() < 0.6:                       # (REC well before the line, not on it)
        t += BAR
    u.tap("REC")
    live(u, [[(0, 9), (2, 9), (3, 21), (5, 9), (7, 7), (8, 9), (10, 12), (12, 7), (14, 4), (15, 7)]], t)
    at(t + BAR * 15.5 / 16), u.tap("REC"), u.tap("REC")
    time.sleep(BAR * 0.6)
    u.tap("UP"), u.tap("UP")
    mix_track(u, send=30)
    u.say("T2: x2 on the grid's edit page, then a different ending")
    u.tap("OSCILLATOR"), time.sleep(0.2), u.tap("OSCILLATOR"), time.sleep(0.3)
    u.turn("4", 1)
    time.sleep(0.4)
    u.turn("1", -4)                                     # step 13 of 16 from the first: wraps from 1
    time.sleep(0.2)
    u.turn("2", 5), time.sleep(0.2)
    u.turn("1", 2), time.sleep(0.2)
    u.turn("2", 3), time.sleep(0.2)
    u.shot("bass grid")


def pad(u):
    u.say("T3: focus, VOICE wavetable")
    u.focus(3)
    voice(u, "wavetable")
    if not u.gm:
        u.set("VOICE", "attack", 300)
        u.set("VOICE", "release", 900)
        u.set("VOICE", "cutoff", 1200)
    u.say("T3: SOURCE melody, chords only")
    u.load("SOURCE", "melody")
    u.set("SOURCE", "mode", "chords")      # (melody's comp knob became mode, 2026-11-26)
    u.shot("pad")


def lead(u):
    u.say("T4: focus, VOICE %s, FX A delay" % LEAD)
    u.focus(4)
    voice(u, LEAD)
    u.load("INSERT", "delay")
    u.say("T4: SOURCE melody, a line in the same key")
    u.load("SOURCE", "melody")
    u.set("SOURCE", "density", 55, tol=3)
    u.shot("lead")


def bars(u, n):
    time.sleep(n * BAR)


def new_set(u):
    u.say("The set's SONG, TYPE to \"a new song\", OK: a new song at the first free number")
    u.stage("SET"), u.tap(SET_STAGE["SONG"]), time.sleep(0.3)
    for _ in range(120):
        if "a new song" in u.rows().get(14, ""):
            break
        u.turn("TYPE", -1), time.sleep(0.1)
    else:
        raise SystemExit("no new song offered: %s" % u.rows().get(14))
    u.tap("OK")
    time.sleep(1.0)
    if "unsaved" in u.rows().get(14, ""):              # the song had changes: asked once more (2026-11-23)
        u.say("The song had unsaved changes: OK again starts the new one")
        u.tap("OK"), time.sleep(1.0)
    u.set("SET", "master", 50)
    if u.state()["running"]:
        transport(u)                                    # stop: back to bar 1
    time.sleep(0.2)
    u.shot("nothing yet")


def bells(u):
    u.say("T5: focus, VOICE %s at two voices, SOURCE hold, MIDI FX euclid, a chord held" % BELLS)
    u.focus(5)
    voice(u, BELLS)
    u.set("MIX", "voices", 2, tol=0.1)
    u.load("SOURCE", "hold")
    u.load("MFX", "euclid")
    chord = [KEYS[n] for n in (21, 24, 28)]
    u.notes_down(chord)
    time.sleep(0.2)
    u.notes_up(chord)                                   # hold keeps them
    mix_track(u, level=6)
    u.shot("bells")


def sweep(u, enc, n, each=0.4, d=3):
    """a slow turn of a knob on the page shown, in small handfuls."""
    for _ in range(n):
        u.turn(enc, d)
        time.sleep(each)


def sections(u):
    u.say("Store the whole thing: KEEP + black 11, scene 1")
    u.store(lab_tracks.scene_key(1))
    u.shot("scene 1 stored")
    bars(u, 6)
    u.say("Breakdown: drums and bass mute on the bar")
    u.track_tap(1), u.track_tap(2)
    bars(u, 2)
    u.shot("breakdown")
    u.say("Scene 2: this breakdown")
    u.store(lab_tracks.scene_key(2))
    bells(u)
    bars(u, 2)
    u.say("T3's %s: a slow sweep on VOICE" % ("volume" if u.gm else "cutoff"))
    u.focus(3)
    u.stage("VOICE")
    knob = "volume" if u.gm else "cutoff"
    c = u.find("VOICE", knob)
    sweep(u, c[knob][0], 20)
    u.shot("sweep")
    u.say("The drop: scene 1, on the bar")
    u.scoped(lambda: u.key(lab_tracks.scene_key(1)))
    bars(u, 8)
    u.say("Bass variation: T2 state 2, its cutoff up")
    u.focus(2)
    u.scoped(lambda: u.key(lab_tracks.state_key(2)))
    bars(u, 1.2)
    if u.gm:
        u.set("VOICE", "program", 39, tol=0.1)      # Synth Bass 2
    else:
        u.set("VOICE", "cutoff", 900)
        u.say("T2: REC + OK, the cutoff down and up over the bass's two bars, REC twice: it moves with the loop")
        c = u.find("VOICE", "cutoff")
        u.tap("REC"), u.tap("OK")
        sweep(u, c["cutoff"][0], 6, each=BAR / 6)
        sweep(u, c["cutoff"][0], 6, each=BAR / 6, d=-3)
        u.tap("REC"), u.tap("REC")
        bars(u, 2.4)                                    # (the hand holds it a loop)
        seen = set()
        for _ in range(8):
            seen.add(u.cells()["cutoff"][1])
            time.sleep(BAR / 4)
        if len(seen) < 3:
            raise SystemExit("the cutoff's move did not play back: %s" % sorted(seen))
        u.store(lab_tracks.state_key(2))
        time.sleep(0.3)
        if "over" in u.rows().get(14, ""):              # (asked: over a state already kept)
            u.tap("OK")
    u.shot("state 2")
    bars(u, 6)
    u.say("Back to state 1")
    u.scoped(lambda: u.key(lab_tracks.state_key(1)))
    bars(u, 4)


def out(u, t):
    """Mute track t if it isn't: a scene may have muted it, and a tap would bring it back."""
    m = re.search(r" m([01]{5})", u.rows().get(12, ""))
    if not m or m.group(1)[t - 1] == "0":
        u.track_tap(t)


def ending(u):
    for t, name in (4, "lead"), (3, "pad"), (5, "bells"), (2, "bass"):
        u.say("Out: " + name)
        out(u, t)
        bars(u, 4)
    u.say("Out: drums, and the transport stops")
    out(u, 1)
    bars(u, 3)
    transport(u)
    u.shot("the end")
    bars(u, 2)


def build(u):
    new_set(u)
    drums(u)
    bass(u)
    pad(u)
    lead(u)
    sections(u)
    ending(u)


# A person's time, roughly (seconds), after the keystroke-level model (Card, Moran, Newell): a press
# (find the button and press it); a hold, the model's mental step (recall the combination: its
# presses are counted too); a reach for a knob; a grip, up to half a turn (the encoders have 20
# detents a turn, so 10), the turn's detents in grips: 1-10 one, 11-20 two; a landing (turned
# past and back: a value aimed at); a look at the screen.
HUMAN_S = {"press": 0.6, "hold": 1.35, "reach": 0.4, "grip": 0.3, "land": 0.4, "read": 0.5}
GRIP = 10


def grips(c):
    if "turns" in c:
        return sum(-(-d // GRIP) for d in c["turns"])
    return max(c["turn"], -(-c["detent"] // GRIP))      # a log from before turns were kept: at least


def human_s(c):
    n = dict(c, grip=grips(c))
    n.setdefault("reach", c["turn"])                    # (an old log: every turn a reach)
    n.setdefault("land", 0)
    return sum(HUMAN_S[k] * n[k] for k in HUMAN_S)


def human(log, path):
    """The steps by what they ask of a person, dearest first: the list to judge by."""
    steps = [e for e in log if "cost" in e and (e["cost"]["press"] or e["cost"]["turn"] or e["cost"]["read"])]
    for e in steps:
        e["human_s"] = round(human_s(e["cost"]), 1)
    cols = ("press", "hold", "turn", "detent", "grip", "land", "read")
    with open(path, "w") as f:
        f.write("| step | " + " | ".join(cols) + " | ~s for a person |\n|---|" + "---|" * len(cols) + "---|\n")
        tot = dict.fromkeys(cols, 0)
        for e in sorted(steps, key=lambda e: -e["human_s"]):
            c = dict(e["cost"], grip=grips(e["cost"]))
            c.setdefault("land", 0)
            for k in cols:
                tot[k] += c[k]
            f.write("| %s | " % e["step"] + " | ".join("%d" % c[k] for k in cols) + " | %.1f |\n" % e["human_s"])
        f.write("| **all** | " + " | ".join("%d" % tot[k] for k in cols)
                + " | %.0f |\n" % sum(e["human_s"] for e in steps))
        f.write("\nSeconds: " + ", ".join("%s %.2f" % kv for kv in HUMAN_S.items())
                + "; a grip is up to %d detents (half a turn).\n" % GRIP)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--out")
    ap.add_argument("--seconds", type=int)
    ap.add_argument("--gm", action="store_true", help="every track on modules/gm: send a font first")
    ap.add_argument("--video", action="store_true", help="the screen as DIR/screen.mp4, not shots")
    ap.add_argument("--rescore", metavar="DIR", help="only write DIR/human.md again from DIR/log.json")
    ap.add_argument("--take4", action="store_true", help="take 4's lead and bells: polysaw and fm2 (on the shelf)")
    a = ap.parse_args()
    if a.rescore:
        human(json.load(open(os.path.join(a.rescore, "log.json"))), os.path.join(a.rescore, "human.md"))
        return
    global LEAD, BELLS
    if a.take4 or a.gm:
        LEAD, BELLS = "polysaw", "fm2"
    if a.out:
        if os.path.exists(os.path.join(a.out, "take.wav")) or os.path.exists(os.path.join(a.out, "log.json")):
            raise SystemExit("%s holds a take already: give a new folder" % a.out)
        os.makedirs(a.out, exist_ok=True)
    u = Player(sendapp.Port(sendapp.find_device()), a.out)
    u.gm = a.gm
    rec = None
    if a.out and a.seconds:
        wav = os.path.join(a.out, "take.wav")
        rec = subprocess.Popen([sys.executable, os.path.join(os.path.dirname(__file__), "listen.py"), "--use", "1,2",
                                "--seconds", str(a.seconds), "--wav", wav])
        time.sleep(1.5)
        u.t0 = time.time()
        if a.video:
            u.video = lab.Video(u.port, os.path.join(a.out, "screen.mp4"), t0=u.t0)
        u.say("(recording)")
    ok = False
    try:
        build(u)
        ok = True
        u.quiet = True
        u.say("done, late %d" % u.state()["late"])
        if u.video:
            time.sleep(3.5)                 # perform_video runs 3 s past the last step
    finally:
        if u.video:
            u.video.stop()
        if a.out:
            json.dump(u.log, open(os.path.join(a.out, "log.json"), "w"), indent=0)
            human(u.log, os.path.join(a.out, "human.md"))
            with open(os.path.join(a.out, "human.md"), "a") as f:
                f.write("\n" + u.vocab.report() + "\n")
        print(u.vocab.report().split("\n")[0], flush=True)
    if rec:
        if ok:
            rec.wait()
        else:                               # the take failed: don't leave a recorder running
            rec.terminate()


if __name__ == "__main__":
    main()
