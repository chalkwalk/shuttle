# SPDX-License-Identifier: MIT
"""R1 and R2 on the unit (docs/ux/PLAN.md 10.6, CUJ.md): a track plays an external synth over USB
MIDI, and the set sends the clock. Read from the computer, on the port lab uses: what the unit sends
there besides lab's SysEx is the MIDI out.

  R1  T1's MIX list `midi out` keys, `out ch` 3: a key pressed is a note on and off on channel 3.
      `midi out` source, a melody on SOURCE, playing: the source's notes go out on channel 3.
      `midi out` off: nothing.
  R2  the set's list `clk out` USB (never SYNC or both: SYNC OUT is the headphones' left, HANDOFF 4): PLAY sends start (FA), then 24 clocks (F8) a beat at the tempo;
      PLAY again stop (FC). `clk out` off again after.

No console row is asked for while a capture runs (a reply's reader drops what comes before it).
Uses a new song; leaves the lines as a new song has them; ends stopped.
"""
import sys, time
from shuttle import u, new_song, finish, row, playing, load, K, capture, messages, notes, r0
import perform

fails = []


def check(what, ok, got):
    print(("ok  " if ok else "FAIL") + " " + what + ": " + str(got), flush=True)
    if not ok:
        fails.append(what)


def clk_out(want):
    """The set's clk out to off or USB, a detent at a time, never past USB: SYNC OUT is the
    headphone jack's left channel and the user's headphones are on it (HANDOFF section 4)."""
    c = u.find("SET", "clk out")
    for _ in range(6):
        w = u.cells().get("clk out", ("", "?"))[1]
        if w in ("SYNC", "both"):
            u.turn(c["clk out"][0], -1); time.sleep(0.5)
            raise SystemExit("FAIL: clk out showed %s: turned back, stopped" % w)
        if w == want:
            u.out_of_set()
            return
        u.turn(c["clk out"][0], 1 if want == "USB" else -1); time.sleep(0.5)
    raise SystemExit("FAIL: clk out never showed %s" % want)


def late(tag):
    print("     late %d  (%s)" % (r0()[1], tag), flush=True)


new_song()
late0 = r0()[1]
u.focus(1); load("VOICE", "wavetable")
u.set("MIX", "midi out", "keys")
u.set("MIX", "out ch", 3)
m = messages(capture(1.0, lambda: (u.key(K[24], 0.3))))
on, off = notes(m, 3)
check("R1 keys: a key is a note on and off on channel 3", len(on) == 1 and len(off) == 1, m[:8])

late("keys")
load("SOURCE", "melody")
u.set("MIX", "midi out", "source")
bpm = u.state()["bpm"]
m = messages(capture(4 * 4 * 60.0 / bpm, lambda: perform.transport(u)))
on, off = notes(m, 3)
playing(False)
check("R1 source: the melody's notes go out on channel 3 (4 bars)", len(on) >= 4, "%d on, %d off" % (len(on), len(off)))
check("R1 source: none on another channel", not [x for x in m if len(x) == 3 and 0x80 <= x[0] < 0xA0 and x[0] & 15 != 2],
      [x for x in m if len(x) == 3][:6])

late("source")
u.set("MIX", "midi out", "off")
m = messages(capture(1.0, lambda: (u.key(K[24], 0.3))))
check("R1 off: a key sends nothing", not [x for x in m if len(x) == 3], m[:8])
u.set("MIX", "midi out", "keys")
u.set("MIX", "out ch", 1)

late("off")
clk_out("USB")
u.out_of_set()
late("clock set")
bpm = u.state()["bpm"]
secs = 3.0
late("before PLAY with the clock")
m = messages(capture(secs, lambda: perform.transport(u)))
print("     playing, clock out: %s" % row(0), flush=True)
ticks = sum(1 for x in m if x == (0xF8,))
want = 24 * bpm / 60 * secs
check("R2: start sent", (0xFA,) in m, [x for x in m if x[0] >= 0xF8 and x[0] != 0xF8][:4])
check("R2: 24 clocks a beat at %.1f BPM (%.0f in %.0f s)" % (bpm, want, secs), abs(ticks - want) <= 0.1 * want + 3, ticks)
m = messages(capture(0.5, lambda: perform.transport(u)))
check("R2: stop sent", (0xFC,) in m, m[:4])
for i in range(4):                          # (the load after the clock: traced, 2026-11-18)
    print("     after stop: %s | %s" % (row(0), row(15)), flush=True)
    time.sleep(1)
clk_out("off")
u.out_of_set()
m = messages(capture(1.0, lambda: perform.transport(u)))
check("R2 off: no clock", (0xF8,) not in m and (0xFA,) not in m, m[:4])
late("clock off")
check("no late block in the whole run", r0()[1] == late0, "%d -> %d" % (late0, r0()[1]))
finish()
print(("PASS" if not fails else "FAIL") + ": midi_out" + ("" if not fails else " " + ", ".join(fails)))
sys.exit(1 if fails else 0)
