#!/bin/bash
# Before/after check for the two rapidfuzz-cpp bug fixes.
# Runs in a Debian trixie container (GCC 14.2, Clang 22) on x86-64 or arm64:
#
#   docker run --rm --platform linux/amd64 \
#     -v <rapidfuzz-cpp unchanged>:/lib-before:ro -v <rapidfuzz-cpp with fixes>:/lib-after:ro \
#     -v <this folder>:/bugs:ro -v <validation/rapidfuzz>:/val:ro python:3.12-slim bash /bugs/check-fixes.sh
#
# Uses --platform linux/arm64 for the Arm run (there the SSE2/AVX2 code is not compiled,
# so only the Levenshtein fix applies).
set -u
export DEBIAN_FRONTEND=noninteractive
apt-get update -qq >/dev/null
apt-get install -y -qq g++ clang-22 libclang-rt-22-dev cmake ninja-build git ca-certificates >/dev/null 2>&1
git -c advice.detachedHead=false clone -q --depth 1 --branch v2.13.10 https://github.com/catchorg/Catch2.git /deps/catch2

ARCH=$(uname -m)
mkdir -p /b
# LeakSanitizer needs ptrace, which Docker does not allow by default
export ASAN_OPTIONS=detect_leaks=0
echo "== $ARCH | $(g++ --version | head -1) | $(clang++-22 --version | head -1)"
if [ "$ARCH" = x86_64 ]; then MODES="sse2 avx2"; else MODES="native"; fi
mflag() { [ "$1" = avx2 ] && echo "-mavx2"; }

for mode in $MODES; do
    F=$(mflag $mode)
    for lib in before after; do
        L=/lib-$lib
        echo "---- $ARCH $mode, library $lib"

        # 1. the project's own test suite, GCC 14 -O2, with ASan + UBSan
        B=/b/$mode-$lib
        cmake -S $L -B $B -G Ninja -DCMAKE_BUILD_TYPE=Release -DRAPIDFUZZ_BUILD_TESTING=1 \
            -DFETCHCONTENT_SOURCE_DIR_CATCH2=/deps/catch2 -DCMAKE_CXX_COMPILER=g++ \
            "-DCMAKE_CXX_FLAGS=$F -fsanitize=address,undefined -fno-omit-frame-pointer" >$B.log 2>&1 &&
            ninja -C $B -j4 >>$B.log 2>&1 # sanitizer builds need a lot of memory: limit parallel compiles
        if [ $? -eq 0 ] && (cd $B && ctest -j4 --output-on-failure >ctest.log 2>&1; true); then
            echo "test suite (GCC 14, ASan+UBSan): $(grep -E 'tests passed' $B/ctest.log)," \
                "sanitizer reports: $(grep -c 'runtime error' $B/ctest.log)"
            grep -oE '[A-Za-z_]+\.hpp:[0-9]+:[0-9]+: runtime error: [^0-9]*' $B/ctest.log | sort | uniq -c
            grep -q '100% tests passed' $B/ctest.log || grep -E 'ERROR|FAILED|Failed' $B/ctest.log | head -10
        else
            echo "test suite build failed"; grep -E 'error|Killed|signal' $B.log | head -10
        fi

        # 2. the reproducers
        g++ -std=c++17 -O1 -g $F -fsanitize=undefined -I$L /bugs/lev_shift_repro.cpp -o /tmp/lev
        echo "lev_shift_repro (UBSan): $(/tmp/lev 2>&1 | grep -cE 'runtime error') sanitizer reports," \
            "$(/tmp/lev 2>/dev/null | grep -c WRONG) wrong results"
        if [ "$ARCH" = x86_64 ]; then
            clang++-22 -std=c++17 -O1 -g $F -fsanitize=type -I$L /bugs/jaro_repro.cpp -o /tmp/ty 2>/dev/null
            echo "jaro_repro (Clang 22 TypeSanitizer): $(/tmp/ty 2>&1 >/dev/null | grep -c 'ERROR: TypeSanitizer') aliasing reports"
        fi

        # 3. the random differential test (same seed as the original finding). It needs the
        #    SSE2/AVX2 batch scorers, which the unchanged library only has on x86.
        [ "$ARCH" = x86_64 ] || continue
        g++ -std=c++17 -O2 $F -I$L /val/difftest.cpp -o /tmp/dt
        echo "difftest (GCC 14 -O2): $(/tmp/dt 400 2026 | grep backend)"
        clang++-22 -std=c++17 -O2 $F -I$L /val/difftest.cpp -o /tmp/dtc
        echo "difftest (Clang 22 -O2): $(/tmp/dtc 400 2026 | grep backend)"
    done
done
echo "== done"
