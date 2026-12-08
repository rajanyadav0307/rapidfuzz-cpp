"""Print median times of two benchmark builds that ran in alternating rounds.
usage: compare.py <label A> <label B> <A json files...> -- <B json files...>"""
import json, statistics, sys

la, lb = sys.argv[1], sys.argv[2]
rest = sys.argv[3:]
split = rest.index("--")
def load(files):
    t = {}
    for f in files:
        for x in json.load(open(f))["benchmarks"]:
            if x.get("aggregate_name") == "median":
                t.setdefault(x["run_name"], []).append(x["real_time"])
    return {k: statistics.median(v) for k, v in t.items()}
a, b = load(rest[:split]), load(rest[split + 1:])
print(f"{'benchmark':28} {la:>14} {lb:>14} {'speed-up':>9}")
for k in a:
    print(f"{k:28} {a[k]:14.0f} {b[k]:14.0f} {a[k] / b[k]:8.3f}x")
