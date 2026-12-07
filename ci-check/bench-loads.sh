#!/bin/bash
# Speed of the SIMD scorers with two fixes for the SSE2/AVX2 strict-aliasing bug:
#   fix138 = load() reads each 64-bit word with memcpy;  pr140 = load(const void*) with _mm_loadu_si128/_mm256_loadu_si256.
# Inside python:3.12-slim (Debian trixie: GCC 14.2, Clang 22) on a real x86-64 runner.
# Usage: bench-loads.sh <compiler> <flags>. Mounts: /fix138, /pr140, /bench (the project's bench/ folder).
set -u
CXX=$1; FLAGS=$2
export DEBIAN_FRONTEND=noninteractive
apt-get update -qq >/dev/null && apt-get install -y -qq g++ clang-22 libbenchmark-dev >/dev/null 2>&1
echo "== $(grep -m1 'model name' /proc/cpuinfo | cut -d: -f2) | $($CXX --version | head -1) | -O3 $FLAGS"
for v in fix138 pr140; do for b in lcs levenshtein jarowinkler; do
    $CXX -std=c++17 -O3 -DNDEBUG $FLAGS -I/$v /bench/bench-$b.cpp -o /tmp/bench_${b}_$v -lbenchmark -lpthread &
done; done
wait
ls /tmp/bench_* | wc -l
# old and new alternate, five rounds, to even out noise from other jobs on the machine
for round in 1 2 3 4 5; do for v in fix138 pr140; do for b in lcs levenshtein jarowinkler; do
    /tmp/bench_${b}_$v --benchmark_filter='SIMD' --benchmark_min_time=0.3s --benchmark_format=csv 2>/dev/null |
        awk -F, -v v=$v -v r=$round 'NR>1 && $1 ~ /SIMD/ {gsub(/"/, "", $1); print r, v, $1, $3}'
done; done; done > /tmp/raw.txt
python3 - <<'PY'
import collections, statistics
t = collections.defaultdict(list)
for line in open("/tmp/raw.txt"):
    r, v, name, ns = line.split()
    t[(name, v)].append(float(ns))
names = sorted({n for n, _ in t})
print(f"{'benchmark':28} {'fix138 ns':>12} {'pr140 ns':>12} {'pr140/fix138':>13}")
ratios = []
for n in names:
    a, b = statistics.median(t[(n, "fix138")]), statistics.median(t[(n, "pr140")])
    ratios.append(b / a)
    print(f"{n:28} {a:12.0f} {b:12.0f} {b / a:13.3f}")
print(f"median pr140/fix138 over {len(ratios)} benchmarks: {statistics.median(ratios):.3f} (min {min(ratios):.3f}, max {max(ratios):.3f})")
PY
