# SPDX-License-Identifier: MIT
"""BACK across a song load on the unit (PLAN 2.5): a new song with fm on T1, kept (KEEP: the
song to load, in format 2, as the songs on the disk from before the rethink are not read); a new
song with wavetable on T1 (unsaved), then the set's SONG, TYPE to the song kept, OK: it loads; BACK (TRACKS + NO) goes back to
the new song as it was, wavetable still on T1; BACK again swaps forward, to the song loaded.
Checks row 0's song (its short form, FaWi; "new" before a save), T1's module and no late block. Uses
a new song; ends stopped.
"""
import re, sys, time
from shuttle import u, new_song, finish, row, r0, perform

fails = []


def check(what, ok, got):
    print(("ok  " if ok else "FAIL") + " " + what + ": " + got, flush=True)
    if not ok:
        fails.append(what)


def song():
    """the song on row 0 by its short form ("FaWi", "new" unsaved)"""
    w = row(0).split()
    return w[0].rstrip("*?") if w else ""


new_song(); u.focus(1)
u.load("VOICE", "fm"); time.sleep(0.5)
u.down("KEEP"); time.sleep(0.5); u.up("KEEP"); time.sleep(1.5)
said = row(14)
kept, name = song(), said[6:].split("  ")[0] if said.startswith("saved ") else ""
check("kept %s (%s)" % (kept, name), name and "*" not in row(0).split()[0], row(0) + " | " + said)
new_song(); u.focus(1)
u.load("VOICE", "wavetable"); time.sleep(0.5)
n = song()
wt = [k for k, v in u.rows().items() if "wavetable" in v]
late0 = r0()[1]
u.stage("SET"); u.tap(perform.SET_STAGE["SONG"]); time.sleep(0.3)
for _ in range(100):                        # TYPE to the song kept (stopped: OK loads at once)
    if name and row(14).startswith(name + ":"):
        break
    u.turn("TYPE", 1); time.sleep(0.3)
u.tap("OK"); time.sleep(1.5)
u.out_of_set()
check("loaded %s" % kept, song() == kept and "OK" not in row(14), row(0) + " | " + row(14))
print("     rows naming wavetable before %s, now %s" % (wt, [k for k, v in u.rows().items() if "wavetable" in v]))
other = song()


def back():
    u.down("TRACKS"); time.sleep(0.05); u.tap("NO"); time.sleep(0.05); u.up("TRACKS"); time.sleep(1.5)


back()
check("back to %s" % n, song() == n, row(0) + " | " + row(14))   # (row 14 soon the module's line)
u.focus(1); time.sleep(0.3)
r = u.rows()
check("wavetable on T1 again", wt and all("wavetable" in r.get(k, "") for k in wt), str([r.get(k, "") for k in wt]))
back()
check("BACK again: forward to %s" % other, song() == other, row(0) + " | " + row(14))
back()                                      # (the new song again, for the late count's sake)
late1 = r0()[1]
check("no late block", late1 == late0, "%d -> %d" % (late0, late1))
finish()
print(("PASS" if not fails else "FAIL") + ": undo_load" + ("" if not fails else " " + ", ".join(fails)))
sys.exit(1 if fails else 0)
