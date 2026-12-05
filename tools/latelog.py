# SPDX-License-Identifier: MIT
"""Shuttle's last 8 late blocks (dropouts) and last 8 voices the governor took, read from the
unit (app/cost.h's `plog`, read with the lab's peek: nothing is written).

    python3 tools/latelog.py [app.out]      (default work/app/app.out: the build that runs)

Each late block: how long ago, the song's place (bar.beat.tick of 4/4), the blocks lost, the late
pass's time (ms, a block is 1.33) and its slowest part (a audio, g governor, u panel input, d
disk, s screen, f flush, n snapshot), whether a module was being made, and each track's time in
that pass. Each governor cut: when, where, the track, the note, why. The address comes from the
build's symbols, so the app.out must be the one the unit runs. (From the elz_1 project's rack,
where Shuttle began: brought over 2026-12-05.)"""
import os
import subprocess
import sys

TOOLS = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(TOOLS)
sys.path.insert(0, TOOLS)
import lab, sendapp  # noqa: E402

CYC_MS = 372000.0
BLK_MS = 64 / 48.0
NT = 5
N = 8
LATE_W = 7 + NT
GOV_W = 6
WHY = {1: "a late block", 2: "no block waited for 0.34 s", 3: "the panel starved",
       4: "a control unseen for 0.1 s"}


def symbol(out, name):
    nm = os.path.join(REPO, "hako/third_party/tic6x/bin/tic6x-elf-nm")
    for line in subprocess.run([nm, out], capture_output=True, text=True, check=True).stdout.splitlines():
        f = line.split()
        if len(f) == 3 and f[2] == name:
            return int(f[0], 16)
    raise SystemExit("no %s in %s" % (name, out))


def peek(port, addr):
    r = lab.cmd(port, 0x17, [addr >> (7 * i) & 0x7F for i in range(5)], want=0x57)
    return lab.decode7n(r[6:11])


def place(pos):
    return "%3d.%d.%02d" % (pos // 96 + 1, pos // 24 % 4 + 1, pos % 24)


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(REPO, "work/app/app.out")
    base = symbol(out, "plog")
    port = sendapp.Port(sendapp.find_device())
    w = lambda i: peek(port, base + 4 * i)      # noqa: E731
    if w(0) != 0x474F4C50:
        raise SystemExit("no log at %08x: the unit runs another build than %s" % (base, out))
    nlate, ngov = w(2), w(3)
    global LATE_W
    if w(1) >= 2:                               # version 2: each part's time, that pass's and the one before
        LATE_W = 7 + NT + 16
    if w(1) >= 3:                               # version 3: the wait's idle call, the start, the flush budget
        LATE_W = 7 + NT + 22
    if w(1) >= 4:                               # version 4: the screen's piece, its estimate, view and drawing
        LATE_W = 7 + NT + 30
    if w(1) >= 5:                               # version 5: the room and the keep at the screen's check
        LATE_W = 7 + NT + 34
    words = [w(i) for i in range(4 + N * LATE_W + N * GOV_W)]
    # "now": the newest entry's block is the best we have without another read; say ages from it
    late = [words[4 + k * LATE_W: 4 + (k + 1) * LATE_W] for k in range(N)]
    gov = [words[4 + N * LATE_W + k * GOV_W: 4 + N * LATE_W + (k + 1) * GOV_W] for k in range(N)]
    newest = max([e[0] for e in late[:min(nlate, N)]] + [g[0] for g in gov[:min(ngov, N)]] + [0])
    print("late blocks: %d since start-up (the last %d, oldest first; times before the newest event)" % (nlate, min(nlate, N)))
    print("   ago      place     lost  pass ms  audio  slowest   load   " + "  ".join("T%d" % (t + 1) for t in range(NT)))
    for k in range(max(0, nlate - N), nlate):
        e = late[k % N]
        blk, pos, lost, total, audio, slow, loading = e[:7]
        part, part_t = chr(slow >> 24) if slow >> 24 else "-", (slow & 0xFFFFFF) * 256 / CYC_MS
        print("%7.1fs  %s  %4d  %7.2f  %5.2f  %s %5.2f  %5s   " % (
            (newest - blk) * BLK_MS / 1000, place(pos), lost, total / CYC_MS, audio / CYC_MS, part, part_t,
            "yes" if loading else "-") + " ".join("%4.2f" % (c / CYC_MS) for c in e[7:7 + NT]))
        if LATE_W > 7 + NT:                     # a audio, g governor, u panel, d disk, s screen, f flush, n crash copy
            for what, ph in ("this pass", e[7 + NT:14 + NT]), ("the one before", e[14 + NT:21 + NT]):
                print("            %-15s " % what + " ".join("%s %.2f" % (c, t / CYC_MS) for c, t in zip("agudsfn", ph)))
            print("            the screen kept %.2f ms for the audio (its peak %.2f)" % (e[21 + NT] / CYC_MS, e[22 + NT] / CYC_MS))
        if LATE_W > 7 + NT + 16:                # signed: a start before the finish is a pass begun early
            sg = lambda v: (v - (1 << 32) if v >= 1 << 31 else v) / CYC_MS   # noqa: E731
            x = e[23 + NT:]
            for k, what in (0, "this pass"), (1, "the one before"):
                print("            %-15s idle call %.2f, began %.2f after its finish, flush given %.2f" % (
                    what, x[k] / CYC_MS, sg(x[2 + k]), x[4 + k] / CYC_MS))
        if LATE_W > 7 + NT + 22:                # screen.h sc_sig: 0 status .. 41 the popover
            x = e[29 + NT:]
            sz = 6 if LATE_W > 7 + NT + 30 else 4
            sg = lambda v: (v - (1 << 32) if v >= 1 << 31 else v) / CYC_MS   # noqa: E731
            for k, what in (0, "this pass"), (1, "the one before"):
                p, est, view, draw = x[sz * k:sz * k + 4]
                print("            %-15s screen: piece %s (learned %.2f), view %.2f, drawing %.2f" % (
                    what, ("round piece %d, ungated" % (p - 100)) if p >= 100 else p - 1 if p else "-",
                    est / CYC_MS, view / CYC_MS, draw / CYC_MS)
                    + (", room %.2f keeping %.2f" % (sg(x[sz * k + 4]), x[sz * k + 5] / CYC_MS) if sz == 6 else ""))
    print("\ngovernor cuts: %d since start-up (the last %d)" % (ngov, min(ngov, N)))
    for k in range(max(0, ngov - N), ngov):
        blk, pos, track, note, why, trk = gov[k % N]
        print("%7.1fs  %s  T%d note %3d  (%s; the track took %.2f ms)" % (
            (newest - blk) * BLK_MS / 1000, place(pos), track + 1, note, WHY.get(why, why), trk / CYC_MS))


if __name__ == "__main__":
    main()
