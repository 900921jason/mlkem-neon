#!/bin/sh
# Run the ref and opt speed binaries alternately, ROUNDS times each, and print
# the median of the per-round medians, so that clock-frequency drift and
# background load affect both builds equally.
# Run inside the Docker image after `make build/ref/speed build/opt/speed`.
ROUNDS=${ROUNDS:-7}
mkdir -p build/speed
i=1
while [ "$i" -le "$ROUNDS" ]; do
  for impl in ref opt; do ./build/$impl/speed > build/speed/$impl-$i.txt; done
  i=$((i + 1))
done
python3 - "$ROUNDS" <<'EOF'
import sys, statistics, glob
rounds = int(sys.argv[1])
def load(impl):
    runs = []
    for i in range(1, rounds + 1):
        rows = {}
        for line in open(f"build/speed/{impl}-{i}.txt").read().splitlines()[1:]:
            name, ns = line.rsplit(None, 1)
            rows[name.strip()] = float(ns)
        runs.append(rows)
    return {k: statistics.median(r[k] for r in runs) for k in runs[0]}
ref, opt = load("ref"), load("opt")
print(f"| Operation | ref (ns) | opt (ns) | Speed-up |")
print(f"|---|---:|---:|---:|")
for k in ref:
    print(f"| {k} | {ref[k]:,.0f} | {opt[k]:,.0f} | {ref[k]/opt[k]:.2f}x |")
EOF
