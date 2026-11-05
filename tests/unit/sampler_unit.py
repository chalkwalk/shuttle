# SPDX-License-Identifier: MIT
"""S1, S2, S5 on the unit (docs/CUJ.md, the sampler). The stick and the computer can't both be on
USB, so three samples go into Shuttle's pool over SysEx first (tools/sendsample.py; made here with
sox): a kick, a hat, a 4 s loop. A new song; T1's VOICE `sampler`, its SOURCE page:
- S1: src 1 the kick, src 2 the hat, by TYPE, encoder 1 and OK; C3 and C#3 then sound (inputs 1-2).
- S2: src 3 the loop; `chop` on src 3, OK: armed; four keys tapped cut it; OK keeps four slices.
- S5: a panel key moves the `slice` knob to it; `all` below C3, a turn of `decay` sets every slice.
Each step read on lab rows 7-10 (the page's lines) and 14. Ends stopped, quiet."""
import os, subprocess, sys, time, wave
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.join(os.path.dirname(os.path.dirname(HERE)), "tools")
OUT = os.environ.get("OUT", os.path.join(os.path.dirname(TOOLS), "work", "scenarios"))
os.makedirs(OUT, exist_ok=True)
SOX = {"kick": "synth 0.4 sine 150-40 fade 0 0.4 0.3",
       "hat": "synth 0.15 whitenoise vol 0.5 highpass 6000 fade 0 0.15 0.12",
       "loop": "synth 4 pluck A1 pluck E2 tremolo 4 90 fade 0 4 0.2"}
from shuttle import u, new_song, finish, row, load, down, up, playing   # noqa: E402
sys.path.insert(0, TOOLS)
import sendsample                           # noqa: E402  (on the port shuttle holds: one process may have it)

POOL = {}                                   # name -> its pool name ("kick H": the letters are new each send)
for name, fx in SOX.items():
    path = os.path.join(OUT, "sampler_unit-%s.wav" % name)
    subprocess.run(["sox", "-n", "-r", "48000", "-c", "1", "-b", "16", path] + fx.split() + ["vol", "0.6"], check=True)
    POOL[name] = sendsample.send(u.port, path, name, quiet=True)
    print("sent %s: %s" % (name, POOL[name]), flush=True)

fails = []


def check(what, ok, got):
    print(("ok  " if ok else "FAIL") + " " + what + ": " + str(got), flush=True)
    if not ok:
        fails.append(what)


def source_page():
    u.stage("VOICE"); time.sleep(0.3)
    for _ in range(10):
        if "[source]" in row(3):
            return True
        u.stage("VOICE"); time.sleep(0.35)
    return False


def to_line(prefix):
    """TYPE to the page's line named prefix (lab row 7 is TYPE's line, marked >; `src 1 ` not `src 10`)"""
    for d in (1, -1):
        for _ in range(24):
            if row(7).startswith(">" + prefix + " "):
                return True
            u.turn("TYPE", d); time.sleep(0.25)
    return False


def choose(word):
    """encoder 1 on the line until its value shows word, then OK"""
    for d in (1, -1):
        for _ in range(24):
            if word in row(7):
                u.tap("OK"); time.sleep(0.8)
                return True
            u.turn("1", d); time.sleep(0.3)
    return False


def heard(key):
    """rms of inputs 1-2 over 2 s (listen.py takes whole seconds) with key struck at 0.3 s"""
    path = os.path.join(OUT, "sampler_unit-key%d.wav" % key)
    p = subprocess.Popen([sys.executable, os.path.join(TOOLS, "listen.py"), "--use", "1,2", "--seconds", "2",
                          "--wav", path], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(0.3); down(key); time.sleep(0.15); up(key)
    p.wait()
    w = wave.open(path); sw = w.getsampwidth()
    x = np.frombuffer(w.readframes(w.getnframes()), dtype={2: np.int16, 4: np.int32}[sw]).astype(float) / 2.0 ** (8 * sw - 1)
    return float(np.sqrt((x ** 2).mean()))


new_song()
u.focus(1); load("VOICE", "sampler")
check("the SOURCE page", source_page(), row(3))

# S1: a kit
for i, name in ((1, "kick"), (2, "hat")):
    ok = to_line("src %d" % i) and choose("pool " + POOL[name])
    check("S1: src %d the %s" % (i, name), ok and POOL[name] in row(7), row(7) + " | " + row(14))
quiet = heard(5)                            # (F3: no slice there)
k, h = heard(0), heard(1)
check("S1: C3 and C#3 sound, F3 not", k > 4 * quiet + 1e-4 and h > 4 * quiet + 1e-4,
      "C3 %.4f, C#3 %.4f, F3 %.4f" % (k, h, quiet))

# S2: a chop
ok = to_line("src 3") and choose("pool " + POOL["loop"])
check("S2: src 3 the loop", ok, row(7) + " | " + row(14))
ok = to_line("chop")
for _ in range(4):                          # the chop's source: src 3
    if "src 3" in row(7):
        break
    u.turn("1", 1); time.sleep(0.3)
check("S2: the chop line on src 3", ok and "src 3" in row(7), row(7))
u.tap("OK"); time.sleep(0.4)
check("S2: armed", "chop: keys start" in row(14), row(14))   # app/source.h CHOP_BANNER
for key in (4, 5, 6, 7):                    # E3 F3 F#3 G3: one cut each, 0.5 s apart
    down(key); time.sleep(0.1); up(key); time.sleep(0.4)
u.tap("OK"); time.sleep(0.8)
said = row(14)
check("S2: OK keeps four slices", "chop: 4 cuts" in said, said)

# S5: shape a slice; all
c = u.find("VOICE", "slice")
down(6); time.sleep(0.15); up(6); time.sleep(0.4)
check("S5: a panel key moves the slice knob", u.cells().get("slice", ("", ""))[1].startswith("F#3"), u.cells().get("slice"))
u.set("VOICE", "slice", "all", first=-1)
d = u.find("VOICE", "decay")["decay"]
u.turn(d[0], -8); time.sleep(0.4)
v_all = u.cells()["decay"][1]
vals = []
for key in (4, 7):
    u.set("VOICE", "slice", ("E3", "G3")[key == 7])     # (at all a key doesn't move the knob)
    vals.append(u.find("VOICE", "decay")["decay"][1])
num = lambda v: float(v.split()[0]) if v[:1].isdigit() else -1.0
# within half a detent (about 2 %): a slice keeps its decay a little more coarsely than the knob
# shows it (83.75 % turned, 83.92 % kept, 2026-11-23); "end" (untouched) would be far off
check("S5: all, a turn of decay sets every slice", all(abs(num(v) - num(v_all)) < 1.0 for v in vals),
      "all %s, E3 %s, G3 %s" % (v_all, *vals))

finish()
print(("PASS" if not fails else "FAIL") + ": sampler_unit" + ("" if not fails else " " + ", ".join(fails)))
sys.exit(1 if fails else 0)
