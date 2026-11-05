#!/bin/sh
# macro against the original Plaits: each model's loudness over time (10 ms windows, two
# notes, eight seeds), the original's 12-frame blocks vs macro as built. Prints how far each
# model is, in dB (mean / most, 50 ms windows). An upstream copy of mi/ is the reference:
#   tools/macrocmp/run.sh /path/to/upstream/mi [decay %]
# (mkdir -p work/macrocmp/up && git archive 0df23dc modules/macro/mi | tar -x -C work/macrocmp/up:
# the tree before the block-size changes, which matches the original at 12 frames bit for bit)
set -e
here=$(cd "$(dirname "$0")" && pwd); root=$here/../..; out=$root/work/macrocmp
ref=$1; decay=${2:-50}; mkdir -p "$out"
build() {   # name sub mi [flags]
    n=$1 s=$2 m=$3; shift 3
    g++ -O2 -w -DTEST -fno-exceptions -I"$root/sdk" -I"$m" -DMACRO_SUB=$s "$@" -o "$out/$n" \
        "$here/render.cpp" "$root/modules/macro/macro.cpp" $(find "$m" -name '*.cc') -lm
}
build ref 12 "$ref" -DHB=48 & build now 24 "$root/modules/macro/mi" & wait
for b in ref now; do for s in 1 2 3 4 5 6 7 8; do SEED=$s "$out/$b" "$decay" > "$out/$b.s$s.txt"; done; done
python3 - "$out" <<'PY'
import math, sys
d = sys.argv[1]
def load(f): return {int(l.split()[0]): [float(x) for x in l.split()[1:]] for l in open(f)}
def avg(v):
    runs = [load(f'{d}/{v}.s{s}.txt') for s in range(1, 9)]
    return {m: [10 * math.log10(sum(sum(10 ** (r[m][i] / 10) for r in runs) / 8 for i in range(j, j + 5)) / 5)
                for j in range(0, 200, 5)] for m in range(24)}
ref, now = avg('ref'), avg('now')
tot = 0
for m in range(24):
    a, b = ref[m], now[m]
    x = [abs(p - q) for p, q in zip(a, b) if max(p, q) > max(a) - 50]
    tot += sum(x) / len(x)
    print('model %2d: %.2f dB mean, %.1f most' % (m, sum(x) / len(x), max(x)))
print('all: %.2f dB mean (random models -- 16 swarm, 17 noise, 18 particles, 19 string -- differ by'
      ' seed in the original itself)' % (tot / 24))
PY
