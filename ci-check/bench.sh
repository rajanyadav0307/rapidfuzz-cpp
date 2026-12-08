#!/bin/bash
# Test only. Benchmarks four builds of this checkout, in alternating rounds (Char and U16Wide strings):
#   base  = this checkout          fi    = with ci-check/force-inline.patch
#   il4   = interleaveCount 4      fiil4 = both
# Works with MSVC (Windows, Git Bash) and GCC (Linux).
set -eu
ROUNDS=${ROUNDS:-2}
MIN=${MIN:-0.5s}
HERE=$PWD
for t in fi il4 fiil4; do git worktree add --detach ../t-$t HEAD > /dev/null; done
PATCH=${PATCH:-ci-check/force-inline.patch}
echo "patch: $PATCH"
git -C ../t-fi apply "$HERE/$PATCH"
git -C ../t-fiil4 apply "$HERE/$PATCH"
sed -i 's/interleaveCount = 3;/interleaveCount = 4;/' ../t-il4/rapidfuzz/distance/LCSseq_impl.hpp ../t-fiil4/rapidfuzz/distance/LCSseq_impl.hpp
grep -c 'interleaveCount = 4;' ../t-il4/rapidfuzz/distance/LCSseq_impl.hpp ../t-fiil4/rapidfuzz/distance/LCSseq_impl.hpp
grep -c RAPIDFUZZ_FORCE_INLINE ../t-fi/rapidfuzz/details/intrinsics.hpp ../t-fiil4/rapidfuzz/details/intrinsics.hpp

src() { if [ "$1" = base ]; then echo "$HERE"; else echo "../t-$1"; fi; }
exe() { if [ -f "../b-$1/bench/Release/bench_$2.exe" ]; then echo "../b-$1/bench/Release/bench_$2.exe"; else echo "../b-$1/bench/bench_$2"; fi; }
for t in base fi il4 fiil4; do
    targets="bench_lcs"
    case $t in base|fi) targets="bench_lcs bench_levenshtein bench_jarowinkler" ;; esac
    cmake -S "$(src $t)" -B ../b-$t -DCMAKE_BUILD_TYPE=Release -DRAPIDFUZZ_BUILD_BENCHMARKS=1 > /dev/null
    cmake --build ../b-$t --config Release --target $targets -j4 > ../build-$t.txt 2>&1 || { cat ../build-$t.txt; exit 1; }
done

run() {
    "$(exe $1 $2)" "--benchmark_filter=_(Cached|SIMD)<(Char|U16Wide), " --benchmark_repetitions=5 --benchmark_report_aggregates_only=true \
        --benchmark_min_time=$MIN --benchmark_out=../r-$1-$2-$3.json --benchmark_out_format=json > /dev/null
}
for r in $(seq 1 "$ROUNDS"); do
    for t in base fi il4 fiil4; do run $t lcs $r; done
    for b in levenshtein jarowinkler; do for t in base fi; do run $t $b $r; done; done
done

PY=python3; command -v python3 > /dev/null && python3 -c 1 2> /dev/null || PY=python
for t in base fi il4 fiil4; do
    echo "### batch against one at a time: $t"
    files=$(ls ../r-$t-*.json)
    $PY ci-check/ratio.py $files
done
for b in lcs levenshtein jarowinkler; do
    echo "### $b: base (A) against force inline (B)"
    $PY ci-check/compare.py base fi ../r-base-$b-*.json -- ../r-fi-$b-*.json
done
echo "### lcs: interleave 3 (A) against 4 (B), both with force inline"
$PY ci-check/compare.py fi fiil4 ../r-fi-lcs-*.json -- ../r-fiil4-lcs-*.json
echo "### lcs: interleave 3 (A) against 4 (B), without force inline"
$PY ci-check/compare.py base il4 ../r-base-lcs-*.json -- ../r-il4-lcs-*.json
