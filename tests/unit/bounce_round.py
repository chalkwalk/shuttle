# SPDX-License-Identifier: MIT
"""The bounce's cut-over by ear (docs/BOUNCE.md, "fed or averaged"; the user, 2026-11-13: "try it in
real recordings and listen to the outcome across the cut over"): Shuttle on the computer
(work/host/bounce_render) plays three sets with no bounce and with each treatment of a shared send
bus; each pair is the same 8 s, from 3 s before the swap to 5 s after. The pairs and their spec go to
work/bounce/; with BLINDWEB set (a blindweb checkout), a blind round is made of them in ROUNDS
(default work/bounce/rounds), as bounce-N.

    BLINDWEB=/path/to/blindweb ROUNDS=/path/to/rounds python3 tests/unit/bounce_round.py"""
import glob, json, os, subprocess, sys, wave
import numpy as np

here = os.path.dirname(os.path.abspath(__file__))
root = os.path.abspath(os.path.join(here, "..", ".."))
work = os.path.join(root, "work", "bounce")
os.makedirs(work, exist_ok=True)
env = dict(os.environ, MTOOLS_SKIP_CHECK="1")

subprocess.run(["make", "-C", root, "-j4", "gmods", "work/host/bounce_render"], check=True, stdout=subprocess.DEVNULL)
img = os.path.join(work, "shuttle.img")
if os.path.exists(img):
    os.remove(img)
subprocess.run(["dd", "if=/dev/zero", "of=" + img, "bs=512", "count=16321", "status=none"], check=True)
subprocess.run(["mkfs.fat", "-F", "16", "-s", "2", "-S", "512", "-r", "512", "-n", "ELZ_1", img], check=True,
               stdout=subprocess.DEVNULL)
subprocess.run(["mmd", "-i", img, "::MODULES"], check=True, env=env)
subprocess.run(["mcopy", "-i", img] + sorted(glob.glob(os.path.join(root, "work", "gmod", "*.MOD"))) + ["::MODULES/"],
               check=True, env=env)


def render(s, var):
    path = os.path.join(work, "s%d-%s.wav" % (s, var))
    out = subprocess.run([os.path.join(root, "work", "host", "bounce_render"), img, str(s), var, path],
                         check=True, capture_output=True, text=True).stdout
    swap = [int(l.split()[1]) for l in out.splitlines() if l.startswith("swap ")]
    print("set %d %-5s %s" % (s, var, " / ".join(out.splitlines())), flush=True)
    return path, swap[0] if swap else None


def cut(path, swap, name):
    w = wave.open(path)
    w.setpos(swap - 3 * 48000)
    data = w.readframes(8 * 48000)
    o = wave.open(os.path.join(work, name + ".wav"), "wb")
    o.setnchannels(2), o.setsampwidth(3), o.setframerate(48000)
    b = np.frombuffer(data, dtype=np.uint8).reshape(-1, 3).astype(np.float32)
    n = len(b) // 2
    ramp = np.ones(n, dtype=np.float32)                 # 10 ms in and out: no click of the cut's own
    ramp[:480], ramp[-480:] = np.linspace(0, 1, 480), np.linspace(1, 0, 480)
    v = (b[:, 0] + b[:, 1] * 256 + b[:, 2] * 65536)
    v = np.where(v >= 1 << 23, v - (1 << 24), v).reshape(-1, 2) * ramp[:, None]
    v = np.round(v).astype(np.int32) & 0xFFFFFF
    o.writeframes(np.stack([v & 255, v >> 8 & 255, v >> 16], axis=-1).astype(np.uint8).tobytes())
    o.close()
    subprocess.run(["flac", "-s", "-f", "--best", "-o", os.path.join(work, name + ".flac"),
                    os.path.join(work, name + ".wav")], check=True)
    return name + ".flac"


sets = {1: ["live", "fed", "fed2", "avg"], 2: ["live", "fed", "avg"], 3: ["live", "auto"]}
files = {}
for s, vs in sets.items():
    got = {v: render(s, v) for v in vs}
    swap = [sw for _, sw in got.values() if sw is not None]
    assert len(set(swap)) == 1, "set %d: the swaps differ: %s" % (s, swap)
    for v, (p, _) in got.items():
        files[(s, v)] = cut(p, swap[0], "s%d-%s" % (s, v))

what = {1: "dry drums, an evolving pad in the reverb, rain (not bounced) also in the reverb; drums + pad bounced",
        2: "a melody in the delay (and a little reverb), dry drums, surf (not bounced) also in the delay; "
           "melody + drums bounced",
        3: "set 1, everything bounced (reverb and delay baked in)"}
label = {"live": "no bounce", "fed": "fed (mono)", "fed2": "fed (stereo)", "avg": "averaged",
         "auto": "baked"}
pairs = []
for s, a, b in [(1, "live", "fed"), (1, "live", "avg"), (1, "fed", "avg"), (1, "fed", "fed2"),
                (2, "live", "fed"), (2, "live", "avg"), (2, "fed", "avg"), (3, "live", "auto")]:
    pairs.append({"a": files[(s, a)], "b": files[(s, b)], "a_label": label[a], "b_label": label[b],
                  "question": "set %d: %s. The swap is at 3 s." % (s, what[s])})
spec = {"title": "ELZ_1: a bounce's cut-over", "seed": 23,
        "brief": "Each clip is 8 s of the same set; 3 s in, some tracks may be swapped for a 2-bar loop of "
                 "themselves (recorded over the 4 s before). Where a pad or rain keeps evolving the loop "
                 "differs after the swap; listen for the cut itself: a jump, a level change, the reverb or "
                 "delay going thin or doubling. Which sounds right, or can't you tell?",
        "columns": ["hear the swap? (no / a little / yes)", "rather have", "note"], "pairs": pairs}
json.dump(spec, open(os.path.join(work, "spec.json"), "w"), indent=1)
if not os.environ.get("BLINDWEB"):
    sys.exit("the pairs and spec are in %s; set BLINDWEB to a blindweb checkout to make a round" % work)
rounds = os.environ.get("ROUNDS") or os.path.join(work, "rounds")
n = 1
while os.path.exists(os.path.join(rounds, "bounce-%d" % n)):
    n += 1
dest = os.path.join(rounds, "bounce-%d" % n)
subprocess.run([sys.executable, os.path.join(os.environ["BLINDWEB"], "make_round.py"), os.path.join(work, "spec.json"),
                dest], check=True)
print("round:", dest)
