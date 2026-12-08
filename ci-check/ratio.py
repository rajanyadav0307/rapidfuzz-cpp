"""Per-pair speed-up of the batch (SIMD) scorers over the one-at-a-time cached scorers.
The SIMD and Cached benchmarks score different numbers of pairs per iteration, so this uses the Rate counter
(pairs per second), not the time. Several JSON files of the same build (rounds) give the median over the rounds.
usage: ratio-rate.py <json files...>"""
import json, re, statistics, sys

rates = {}
for f in sys.argv[1:]:
    for x in json.load(open(f))["benchmarks"]:
        if x.get("aggregate_name") == "median":
            rates.setdefault(x["run_name"], []).append(x["Rate"])
rate = {k: statistics.median(v) for k, v in rates.items()}
print(f"{'scorer':12} {'strings':>9} {'length':>6} {'one at a time (pairs/s)':>24} {'batch (pairs/s)':>16} {'speed-up':>9}")
for name, r in rate.items():
    m = re.match(r"BM_(\w+)_SIMD<(\w+), ([0-9, ]+)>$", name)
    if not m:
        continue
    cached = rate.get(f"BM_{m.group(1)}_Cached<{m.group(2)}, {m.group(3)}>")
    if cached:
        print(f"{m.group(1):12} {m.group(2):>9} {m.group(3):>6} {cached:24.4g} {r:16.4g} {r / cached:8.1f}x")
