#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Songs with a latch, made before 2026-12-03, to the hold module (docs/design/2026-12-03-hold-design.md).

Shuttle no longer reads a state's latch ("H j notes" lines: it drops them), so a song that used one
would lose the chord. This rewrites each song in place, the old file kept beside it as .BAK:

    tools/latch_to_hold.py SONG.CFG... [--dry-run]

For each track with an H line:
- SOURCE empty: hold goes there.
- SOURCE a module that also works as a MIDI FX (euclid, arp, ...): it moves to the first free MIDI FX
  slot, first in their order, with its values in every state, its saved data and its bypass; hold
  goes into SOURCE.
- Otherwise (seq or seq2 in SOURCE, or no MIDI FX slot free): hold can't come before it, so the
  latch is dropped, and said.
hold is frozen with pass on in each state that had a latch (a key no longer replaces the chord,
as with the latch), its set the notes at velocity 100; a state without one gets hold unfrozen and
empty. A song with no H line is left as it is.
"""
import argparse
import glob
import os
import re
import shutil
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
S_MIDI, S_MFX, NMFX = 0, 4, 3
MFX_BYPASS = 1 << 5
NSET = 16
HOLD_NAMES = "freeze|pass|restart|" + "|".join("note %d" % k for k in range(1, NSET + 1))


def mfx_modules():
    """the modules that work as a MIDI FX too: their descriptor says MOD_F_MFX"""
    out = set()
    for f in glob.glob(os.path.join(ROOT, "modules", "*", "*.c")) + glob.glob(os.path.join(ROOT, "modules", "*", "*.cpp")):
        if re.search(r"\bMOD_F_MFX\b", open(f, errors="replace").read()):
            out.add(os.path.basename(os.path.dirname(f)))
    return out


def hold_values(notes):
    """hold's values for a state: frozen with pass on and the notes (velocity 100), or none"""
    if not notes:
        return [0, 1, 1] + [0] * NSET
    notes = sorted(set(notes))[:NSET]
    return [1, 1, 1] + [n * 128 + 100 for n in notes] + [0] * (NSET - len(notes))


def convert_track(lines, tno, can_mfx, say):
    """one track's lines (from its T line) converted; unchanged if it has no H line"""
    hs = {}
    for l in lines:
        if l.startswith("H "):
            f = l.split()
            hs[int(f[1])] = [int(x) for x in f[2:] if 0 <= int(x) < 128]
    if not hs:
        return lines
    src = next((l for l in lines if l.startswith("0 ")), None)
    src_name = src.split()[1] if src else None
    used = {int(l[0]) for l in lines if re.match(r"[456] ", l)}
    free = [k for k in range(NMFX) if S_MFX + k not in used]
    move = src_name is not None
    if move and (src_name not in can_mfx or not free):
        say("T%d: %s in SOURCE can't have hold before it%s: its latch dropped"
            % (tno + 1, src_name, "" if free else " (no MIDI FX slot free)"))
        return [l for l in lines if not l.startswith("H ")]
    to = S_MFX + free[0] if move else None
    k_state = next((int(l.split()[1]) for l in lines if l.startswith("K ")), 0)
    out = []

    def slot_line(l, prefix_len):
        """a line naming slot 0 (its slot is field prefix_len) moved to `to`"""
        f = l.split(" ")
        f[prefix_len] = str(to)
        return " ".join(f)

    for l in lines:
        f = l.split(" ")
        if l.startswith("H "):
            continue
        if move and f[0] == "B":
            b = int(f[1])
            if b & 1:
                b = (b & ~1) | MFX_BYPASS << (to - S_MFX)
            out.append("B %d" % b)
            continue
        if move and f[0] == "C":
            b = int(f[2])
            if b & 1:
                f[2] = str((b & ~1) | MFX_BYPASS << (to - S_MFX))
            out.append(" ".join(f))
            continue
        if move and f[0] == "F":
            order = [int(x) for x in f[1:]]
            k = to - S_MFX
            out.append("F " + " ".join(str(x) for x in [k] + [x for x in order if x != k]))
            continue
        if move and f[0] in ("n", "z") and f[1] == "0":
            out.append(slot_line(l, 1))
            continue
        if move and f[0] == "c" and f[2] == "0":
            out.append(slot_line(l, 2))
            continue
        if move and f[0] == "0":
            out.append(slot_line(l, 0))
            continue
        if move and f[0] == "W":
            say("T%d: knob moves kept as they were (check them)" % (tno + 1))
        out.append(l)
    # hold's lines: each state's values after its C line, the live module and its names last
    res = []
    for l in out:
        res.append(l)
        if l.startswith("C "):
            j = int(l.split()[1])
            res.append("c %d 0 %s" % (j, " ".join(str(v) for v in hold_values(hs.get(j)))))
    res.append("0 hold " + " ".join(str(v) for v in hold_values(hs.get(k_state))))
    res.append("n 0 " + HOLD_NAMES)
    say("T%d: hold in SOURCE%s, frozen with the latch's notes" % (tno + 1, ", %s to MIDI FX %d" % (src_name, to - S_MFX + 1) if move else ""))
    return res


def convert(txt, say):
    lines = txt.split("\n")
    if not any(l.startswith("H ") for l in lines):
        return txt
    can_mfx = mfx_modules()
    head, tracks, cur = [], [], None
    for l in lines:
        if l.startswith("T "):
            cur = [l]
            tracks.append(cur)
        elif cur is None:
            head.append(l)
        else:
            cur.append(l)
    out = list(head)
    for tr in tracks:
        tno = int(tr[0].split()[1])
        body = tr
        trail = []
        while body and body[-1] == "":          # (the file's last newline stays last)
            trail.append(body.pop())
        out += convert_track(body, tno, can_mfx, say) + trail
    return "\n".join(out)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("songs", nargs="+")
    ap.add_argument("--dry-run", action="store_true", help="say what would change; write nothing")
    a = ap.parse_args()
    for p in a.songs:
        txt = open(p).read()
        said = []
        new = convert(txt, said.append)
        for s in said:
            print("%s: %s" % (os.path.basename(p), s))
        if new == txt or a.dry_run:
            continue
        shutil.copyfile(p, p + ".BAK")
        with open(p, "w") as f:
            f.write(new)


if __name__ == "__main__":
    main()
