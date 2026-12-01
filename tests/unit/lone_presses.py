# SPDX-License-Identifier: MIT
"""T5 on the unit (docs/ux/PLAN.md 10.7, CUJ.md): a press of each button alone, by accident,
mid-set: nothing lost. A new song; fm on T1, a phrase entered by steps on seq (E1), wavetable
on T2; playing. Then, alone, each as a hand would undo it if it needs undoing: the five stage
buttons (back to VOICE after), TYPE a detent and then a stage tapped (the choice dropped), OK, NO,
UP then DOWN, REC then NO (called off before the grid), KEEP (the song saved), TRACKS (the SET
face) and TRACKS again. After each: rows 1-6 (the stages, the sends) and the octave, transpose and
mutes of row 12 as before, still playing. At the end: the phrase's notes from T1's MIDI out
(`source`), two bars, the same as before the presses. Ends stopped, MIDI out as it was.
"""
import sys, time
from shuttle import u, new_song, finish, row, playing, load, capture, messages, notes
import perform

fails = []


def check(what, ok, got):
    print(("ok  " if ok else "FAIL") + " " + what + ": " + str(got), flush=True)
    if not ok:
        fails.append(what)


def look():
    r = u.rows()
    rows = [r.get(n, "").strip().lstrip(">") for n in range(1, 7)]
    rows = [" ".join(x.replace("[", " [").split()[:2]) for x in rows]    # the stage and its module
    oct_tr = " ".join(r.get(12, "").split()[:4])
    mutes = [w for w in r.get(12, "").split() if w.startswith("m") and w[1:].isdigit()]
    return rows, oct_tr, mutes


def phrase(bars=2):
    bar = 4 * 60.0 / u.state()["bpm"]
    on, _ = notes(messages(capture(bar * bars)), 2)
    return sorted(set(x[1] for x in on))


new_song()
u.focus(2); load("VOICE", "wavetable")
u.focus(1); load("VOICE", "fm")
load("SOURCE", "seq")
u.play([0, 4, None, 7, 12, None, 7, 4])
u.set("MIX", "midi out", "source")
u.set("MIX", "out ch", 2)
u.stage("VOICE"); time.sleep(0.3)
playing(True); time.sleep(1.0)
before = phrase()
print("     the phrase:", before, flush=True)
check("the phrase plays", len(before) >= 3, before)
u.stage("VOICE"); time.sleep(0.3)
ref = look()
print("     as it is:", ref, flush=True)


def after(what):
    time.sleep(0.4)
    now = look()
    check(what + ": nothing lost", now == ref and u.state()["running"],
          "running %s; %s" % (u.state()["running"], now if now != ref else "as before"))


for s in ("SOURCE", "MFX", "INSERT", "MIX", "VOICE"):
    u.tap(perform.STAGE[s]); time.sleep(0.3)
u.tap(perform.STAGE["VOICE"]); time.sleep(0.2)     # (VOICE again pages it: once more round to page 1
u.stage("VOICE")                                    # is not needed for the rows read)
after("the five stage buttons")
u.turn("TYPE", 1); time.sleep(0.3); u.tap(perform.STAGE["VOICE"]); time.sleep(0.3)
after("TYPE a detent, then a stage (the choice dropped)")
u.tap("OK"); after("OK alone")
u.tap("NO"); after("NO alone")
u.tap("UP"); time.sleep(0.3); u.tap("DOWN"); after("UP, then DOWN")
u.tap("REC"); time.sleep(0.1); u.tap("NO"); time.sleep(0.3)
check("REC alone, then NO: called off", "REC" not in row(14) or "off" in row(14) or "called" in row(14), row(14))
after("REC, then NO")
u.tap("KEEP"); time.sleep(0.3)
check("KEEP tapped: the hint, no save", "hold KEEP" in row(14), row(14))
time.sleep(1.2); after("KEEP alone (the hint: a save is a hold)")
u.tap("TRACKS"); time.sleep(0.5); u.tap("TRACKS"); after("TRACKS, and again (slow: two hints, no latch)")
now = phrase()
check("the phrase as it was", now == before, "%s (before %s)" % (now, before))
playing(False)
u.focus(1)
u.set("MIX", "midi out", "keys")
u.set("MIX", "out ch", 1)
finish()
print(("PASS" if not fails else "FAIL") + ": lone_presses" + ("" if not fails else " " + ", ".join(fails)))
sys.exit(1 if fails else 0)
