#!/usr/bin/env python3
"""Measure what each module costs on the unit (docs/PERFORM.md, cost): Shuttle running
with lab (tools/lab.py), each engine loaded into VOICE by TYPE and played with 0, 1, 2, 4
and 8 notes, struck again and again (attacks cost most); each effect loaded into FX A with
polysaw playing four notes. It reads Shuttle's per-slot peaks (lab row 13: the most
cycles a block over the last 0.7-1.4 s, tenths of a % of a block) and prints COSTS.CFG
lines:

    E name base v1 v2 v4 v8         an engine: tenths of a % with 0, 1, 2, 4, 8 notes
    S name base v1 v2 v4 v8         the same notes struck once, into silence: the strike's peak
    H name base v1 v2 v4 v8         the same notes held, 2.6 s after the strike: what they cost
                                    ringing (a decaying engine: what is left of them)
    F name cost                     an effect
    M name v0 v1 ...                a mono engine by its first parameter, four notes

    tools/bench.py [--engines a,b] [--effects c,d] [--models macro] [--out COSTS.CFG]

A mono engine run as instances (macro) is played with Shuttle's voices as they are.

E is what Shuttle's table uses: playing, each strike over the last one's release, so n notes
are up to 2n voices and an engine's voice limit flattens it (fm: 6, so 4 notes and 8 cost the
same). S and H take it apart: S - H is the strike's own cost (note-on set-up, an attack), H per
note the voice's, E - S the tails (2026-11-06). Shuttle reads E, M and F lines only."""
import argparse
import re
import subprocess
import sys
import time

ENGINES = "polysaw,wavetable,fm2,fm,acid,modal,drums,gm,pd,fold,speech,chiptune,terrain,mallet,pluck,drone,wind,rain,surf,fire,organism,weather,macro,blow"
EFFECTS = "delay,reverb,chorus,drive,tape,grains,filter"


def lab(*a):
    r = subprocess.run([sys.executable, "-I", "tools/lab.py", *a], capture_output=True, text=True, timeout=30)
    return r.stdout


def row(n):
    for line in lab("text").splitlines():
        if line[:2].strip() == str(n):
            return line[3:]
    return ""


def find_row(name):
    for line in lab("text").splitlines():
        if line[3:].lstrip(" >").startswith(name + " "):
            return line[3:]
    return ""


def midi_port():
    out = subprocess.run(["amidi", "-l"], capture_output=True, text=True).stdout
    for line in out.splitlines():
        if "ELZ_1" in line:
            return line.split()[1]
    sys.exit("no ELZ_1 MIDI port")


def send(port, hexs):
    subprocess.run(["amidi", "-p", port, "-S", hexs], check=True)


def all_off(port):
    """Every note the bench plays, off (CC 123 too), then time for releases to end."""
    send(port, " ".join("80 %02X 00" % n for n in range(36, 90)) + " B0 7B 00")
    time.sleep(3)


def load(button, rowname, module):
    """Focus the stage, then TYPE one step at a time until the row shows the module; OK."""
    lab("press", button)
    time.sleep(1)
    for _ in range(30):
        if re.search(r"\s" + re.escape(module) + r"\b", find_row(rowname)):
            lab("press", "Shuttle:OK")
            time.sleep(2)
            if "over:" in row(14):          # over the track's budget: load it anyway
                lab("turn", "TYPE", "1")    # (8 voices: gm, macro; 2026-11-07)
                time.sleep(0.3)
                lab("press", "Shuttle:OK")
                time.sleep(2)
            return True
        lab("turn", "TYPE", "1")
        time.sleep(1.2)
    return False


def slots():
    m = re.search(r"slot m(\d+) e(\d+) a(\d+) b(\d+) x(\d+)", row(13))
    return dict(zip("meabx", map(int, m.groups()))) if m else None


def peak(port, notes, key, secs=2.5):
    """Strike the notes again and again for secs; the slot's peak (tenths of a %)."""
    on = " ".join("90 %02X 64" % n for n in notes)
    off = " ".join("80 %02X 00" % n for n in notes)
    end = time.time() + secs
    while time.time() < end:
        if notes:
            send(port, off + " " + on)
        time.sleep(0.25)
    best = 0
    for _ in range(3):
        s = slots()
        if s:
            best = max(best, s[key])
        time.sleep(0.3)
    return best


def measure(port, notes, key):
    """(strike, held, again) for these notes: one strike from silence, read at once; the same
    held 2.6 s, read once the strike is out of the window; then struck again and again."""
    on = " ".join("90 %02X 64" % n for n in notes)
    all_off(port)
    if not notes:
        v = peak(port, [], key)
        return v, v, v
    send(port, on)
    t0 = time.time()
    time.sleep(0.2)
    strike = 0
    for _ in range(3):
        s = slots()
        if s:
            strike = max(strike, s[key])
        time.sleep(0.2)
    time.sleep(max(0, 2.6 - (time.time() - t0)))
    s = slots()
    held = s[key] if s else 0
    again = peak(port, notes, key)
    all_off(port)
    return strike, held, again


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--engines", default=ENGINES)
    ap.add_argument("--effects", default=EFFECTS)
    ap.add_argument("--models", default="")
    ap.add_argument("--out")
    a = ap.parse_args()
    port = midi_port()
    chord = [48, 55, 60, 64, 67, 71, 74, 76]
    lines = []
    for e in filter(None, a.engines.split(",")):
        if not load("FILTER", "VOICE", e):
            print("# %s: not found" % e, flush=True)
            continue
        r = [measure(port, chord[:n], "e") for n in (0, 1, 2, 4, 8)]
        for k, tag in ((2, "E"), (0, "S"), (1, "H")):
            lines.append("%s %s %s" % (tag, e, " ".join(str(x[k]) for x in r)))
            print(lines[-1], flush=True)
    for e in filter(None, a.models.split(",")):
        if not load("FILTER", "VOICE", e):
            print("# %s: not found" % e, flush=True)
            continue
        for _ in range(5):                  # its first page: a module with pages may show
            if re.search(r"\bmodel\b", row(7)):   # another (macro's [env]: 2026-11-02)
                break
            lab("press", "FILTER")          # again: the next page
            time.sleep(1)
        lab("turn", "1", "-30")             # encoder 1 is the first parameter
        time.sleep(0.5)
        v, seen = [], None
        while row(7) != seen:
            seen = row(7)
            v.append(peak(port, chord[:4], "e", 3.0))
            send(port, " ".join("80 %02X 00" % n for n in chord) + " B0 7B 00")
            time.sleep(1.5)
            lab("turn", "1", "1")
            time.sleep(0.3)
        lines.append("M %s %s" % (e, " ".join(map(str, v))))
        print(lines[-1], flush=True)
    if a.effects:
        load("FILTER", "VOICE", "polysaw")
        for f in filter(None, a.effects.split(",")):
            if not load("EFFECTS", "INSERT", f):
                print("# %s: not found" % f, flush=True)
                continue
            lines.append("F %s %d" % (f, peak(port, chord[:4], "a")))
            print(lines[-1], flush=True)
        all_off(port)
    if a.out:
        with open(a.out, "w") as f:
            f.write("# tools/bench.py: tenths of a % of a 64-frame block, peaks\n" + "\n".join(lines) + "\n")


if __name__ == "__main__":
    main()
