"""Speed-up of the batch (SIMD) scorers over the one-at-a-time cached scorers, from google-benchmark JSON files.
Several files of the same build (rounds) give the median over the rounds.
usage: ratio.py <json files...>"""
import json, re, statistics, sys
times = {}
for f in sys.argv[1:]:
    for x in json.load(open(f))["benchmarks"]:
        if x.get("aggregate_name") == "median":
            # wall clock: Windows CPU time only ticks every 15.6 ms
            times.setdefault(x["run_name"], []).append(x["real_time"])
rate = {k: statistics.median(v) for k, v in times.items()}
print(f"{'scorer':14} {'length':>6} {'one at a time (ns)':>19} {'batch (ns)':>12} {'speed-up':>9}")
for name, t in rate.items():
    m = re.match(r"BM_(\w+)_SIMD<([0-9, ]+)>$", name)
    if not m:
        continue
    cached = rate.get(f"BM_{m.group(1)}_Cached<{m.group(2)}>")
    if cached:
        print(f"{m.group(1):14} {m.group(2):>6} {cached:19.0f} {t:12.0f} {cached / t:8.1f}x")
