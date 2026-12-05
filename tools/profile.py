# SPDX-License-Identifier: MIT
"""Shuttle's headroom profile (app/prof.h), read from the unit with the lab's peek (nothing is
written): every block's audio time by the bar's 16th, by blocks since a 16th began (downbeats apart:
is a chord's cost its onset or the voices it leaves?), the dearest blocks with each track's time and
note-ons, and how long controls took to reach the panel (the slowest 8, with what they waited on).

    python3 tools/profile.py snap FILE.json           the counts now, to compare later
    python3 tools/profile.py report [--since FILE]     what happened (since that snap)
    python3 tools/profile.py run -- CMD ...            snap, run CMD, report what it did

The counts grow from Shuttle's start-up, so a run's own is the difference of two snaps; the dearest
blocks and slow controls are those newer than the snap. The address comes from the build's symbols:
the app.out must be the one the unit runs (--out, default work/app/app.out). A block is 1.33 ms
(496000 cycles); the audio part's share of it is what has to fit. (From the elz_1 project's rack,
where Shuttle began: brought over 2026-12-05.)"""
import argparse
import json
import os
import subprocess
import sys

TOOLS = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(TOOLS)
sys.path.insert(0, TOOLS)
import lab, sendapp  # noqa: E402
from latelog import symbol, place  # noqa: E402



BLOCK = 496000
NT = 5
STEPS, BINS, K, TOP, UBINS, UTOP = 33, 20, 16, 16, 10, 8
TOPW = 4 + NT + 1 + 4                                   # (version 5: the four parts outside the tracks)
UW = 13
UEDGE = ["<2", "2-5", "5-10", "10-20", "20-50", "50-100", "100-200", "200-500", "0.5-1 s", ">1 s"]


def layout():
    """(name, words) in the order of prof.h's struct."""
    return [("head", 4), ("hist", STEPS * BINS), ("smax", STEPS), ("ssum", STEPS),
            ("kn", 2 * K), ("ksum", 2 * K), ("kmax", 2 * K), ("ons", 2 * K), ("ktrk", 2 * K * NT),
            ("ntop", 1), ("top", TOP * TOPW), ("uhist", UBINS), ("nutop", 1), ("utop", UTOP * UW),
            ("launch_max", NT), ("launch_n", NT), ("launch_sets", NT), ("launch_part", NT * 4)]


def peek_many(port, addr, n):
    out = []
    for i in range(n):
        r = lab.cmd(port, 0x17, [(addr + 4 * i) >> (7 * j) & 0x7F for j in range(5)], want=0x57)
        out.append(lab.decode7n(r[6:11]))
    return out


def snap(port, out):
    base = symbol(out, "prof")
    total = sum(n for _, n in layout())
    w = peek_many(port, base, total)
    if w[0] != 0x464F5250:
        raise SystemExit("no profile at prof (another build? magic %08x)" % w[0])
    if w[1] != 5:
        raise SystemExit("profile version %d: this reads 5 (rebuild Shuttle or use the tools of its commit)" % w[1])
    d, i = {}, 0
    for name, n in layout():
        d[name] = w[i:i + n]
        i += n
    d["blk_n"] = peek_many(port, symbol(out, "blk_n"), 1)[0]
    return d


def diff(a, b, key):
    return [x - y for x, y in zip(a[key], b[key])] if b else list(a[key])


def pct(cyc):
    return 100.0 * cyc / BLOCK


def quantile(hist, q):
    n = sum(hist)
    if not n:
        return 0.0
    c = 0
    for i, h in enumerate(hist):
        c += h
        if c >= q * n:
            return 100.0 * (i + 1) / BINS
    return 100.0


def report(now, then):
    blocks = now["head"][2] - (then["head"][2] if then else 0)
    playing = now["head"][3] - (then["head"][3] if then else 0)
    hist, ssum = diff(now, then, "hist"), diff(now, then, "ssum")
    print("blocks %d (%.0f s), playing %d (%.0f s)" % (blocks, blocks * 64 / 48000, playing, playing * 64 / 48000))
    allh = [sum(hist[s * BINS + b] for s in range(STEPS)) for b in range(BINS)]
    print("audio part, every block: p50 <%.0f %%, p99 <%.0f %%, p99.9 <%.0f %%, over 90 %%: %d blocks, a whole block or more: %d"
          % (quantile(allh, .5), quantile(allh, .99), quantile(allh, .999), sum(allh[18:]), allh[-1]))
    print("\nby the bar's 16th (playing; the largest since start-up, the snaps can't take it apart):")
    print("  step  blocks   mean %   p99 <%   max %   " + "  [blocks by 20ths of a block, from 50 % up]")
    for s in range(STEPS):
        h = hist[s * BINS:(s + 1) * BINS]
        n = sum(h)
        if not n:
            continue
        name = "stop" if s == 32 else "%d.%d" % (s // 4 + 1, s % 4 + 1)
        print("  %-5s %7d   %5.1f   %5.0f   %5.1f    %s" % (name, n, ssum[s] / n / 10.0, quantile(h, .99),
              pct(now["smax"][s]), " ".join("%d" % x for x in h[10:])))
    kn, ks, ko, kt = diff(now, then, "kn"), diff(now, then, "ksum"), diff(now, then, "ons"), diff(now, then, "ktrk")
    print("\nblocks after a block with note-ons (onset or polyphony?): k 0 is that block; mean audio %, each track's mean %,")
    print("the note-ons that began it (mean); max audio % since start-up")
    for d, name in ((0, "after a downbeat's note-ons"), (1, "after other note-ons")):
        print("  " + name)
        for k in range(K):
            i = d * K + k
            if kn[i]:
                tr = [kt[(d * K + k) * NT + t] / kn[i] / 10.0 for t in range(NT)]
                print("    k %2d%s %6d blocks  %5.1f %%  tracks %s  ons %4.1f  max %4.0f %%" % (
                      k, " ", kn[i], ks[i] / kn[i] / 10.0, " ".join("%4.1f" % x for x in tr),
                      ko[i] / kn[i], pct(now["kmax"][i])))
    since = then["blk_n"] if then else 0
    tops = []
    for i in range(min(now["ntop"][0], TOP)):
        w = now["top"][i * TOPW:(i + 1) * TOPW]
        if w[0] >= since:
            tops.append(w)
    tops.sort(key=lambda w: -w[2])
    print("\nthe dearest blocks%s: audio %%, where, note-ons by track, each track's %%; outside the tracks: before them,"
          " the sends, the master, the rest (%%)" % (" (since the snap)" if then else ""))
    for w in tops:
        ons = [(w[3] >> (6 * t)) & 63 for t in range(NT)]
        print("  %5.1f %%  %-9s %s  ons %s  tracks %s" % (pct(w[2]), place(w[1]) if w[9] else "stopped",
              "%6.1fs ago" % ((now["blk_n"] - w[0]) * 64 / 48000), "/".join("%d" % o for o in ons),
              " ".join("%4.1f" % pct(c) for c in w[4:4 + NT])) + "  out %s" % " ".join("%4.1f" % pct(c) for c in w[10:14]))
    ln = diff(now, then, "launch_n")
    print("\nstates and scenes put in at the grid (since start-up, the dearest: %% of a block): %s" % "  ".join(
          "T%d %d, %.1f %% (%d values set)" % (t + 1, ln[t], pct(now["launch_max"][t]), now["launch_sets"][t]) for t in range(NT)))
    print("  their parts (%% of a block: before scene_go, the store, the recall or glide, the rest): %s" % "  ".join(
          "T%d %s" % (t + 1, " ".join("%.1f" % pct(c) for c in now["launch_part"][4 * t:4 * t + 4])) for t in range(NT)))
    uh = diff(now, then, "uhist")
    n = sum(uh)
    print("\ncontrol to panel (%d changes, ms): " % n + "  ".join("%s %d" % (e, c) for e, c in zip(UEDGE, uh) if c))
    nut = now["nutop"][0]                  # (the slowest 8 since start-up)
    slow = []
    for i in range(min(nut, UTOP)):
        w = now["utop"][i * UW:(i + 1) * UW]
        if w[0] >= since:
            slow.append(w)
    for w in sorted(slow, key=lambda w: -w[2]):
        drew = [i for i in range(32) if w[8] >> i & 1]
        print("  slow: %4.0f ms at %s, CPU %d %%, %.1f s ago; %d passes: no room %d, a piece left out %d, between rounds %d; "
              "drew pieces %s; the view needs %.2f ms" % (w[2] / 1000, place(w[1]), w[3], (now["blk_n"] - w[0]) * 64 / 48000,
              w[4], w[5], w[6], w[7], ",".join(map(str, drew)) or "-", w[9] / 372000.0))
        print("        the last piece left out: %d, its cost %.3f ms, %.3f ms left of the budget" % (w[10], w[11] / 372000.0, w[12] / 372000.0))


def main():
    # run's command is what follows "--", split off first: argparse's REMAINDER took --since too,
    # so `report --since FILE` reported everything since start-up (2026-12-05)
    argv = sys.argv[1:]
    cmd = argv[argv.index("--") + 1:] if "--" in argv else []
    argv = argv[:argv.index("--")] if "--" in argv else argv
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("what", choices=["snap", "report", "run"])
    ap.add_argument("file", nargs="?")
    ap.add_argument("--since")
    ap.add_argument("--out", default=os.path.join(REPO, "work/app/app.out"))
    a = ap.parse_args(argv)
    if a.what == "snap" and not a.file:
        ap.error("snap needs a FILE to write")
    if a.what == "report" and a.file:       # (report FILE: the same as report --since FILE)
        if a.since:
            ap.error("report: a FILE or --since, not both")
        a.since = a.file
    if a.what == "run":
        cmd = ([a.file] if a.file else []) + cmd
        if not cmd:
            ap.error("run needs a command: run -- CMD ...")
    port = sendapp.Port(sendapp.find_device())
    if a.what == "snap":
        json.dump(snap(port, a.out), open(a.file, "w"))
    elif a.what == "report":
        then = json.load(open(a.since)) if a.since else None
        report(snap(port, a.out), then)
    else:
        then = snap(port, a.out)
        port.close()
        subprocess.run(cmd)
        port = sendapp.Port(sendapp.find_device())
        report(snap(port, a.out), then)


if __name__ == "__main__":
    main()
