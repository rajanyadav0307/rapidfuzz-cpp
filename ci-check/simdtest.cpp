// Lane-by-lane test of every operation in the RapidFuzz vector layer
// (simd_neon.hpp / simd_sse2.hpp / simd_avx2.hpp) against plain scalar math.
// This covers operations the scorers do not use today (>, <, >>, != ...).
//
// build: c++ -std=c++17 -O2 -I<rapidfuzz-cpp> simdtest.cpp -o simdtest
#include <rapidfuzz/details/simd.hpp>

#include <cstdio>
#include <cstring>
#include <limits>
#include <random>

#ifndef RAPIDFUZZ_SIMD
#    error "RAPIDFUZZ_SIMD is not enabled for this target"
#endif

#if defined(RAPIDFUZZ_NEON)
using namespace rapidfuzz::detail::simd_neon;
static const char* backend = "NEON";
#elif defined(RAPIDFUZZ_AVX2)
using namespace rapidfuzz::detail::simd_avx2;
static const char* backend = "AVX2";
#else
using namespace rapidfuzz::detail::simd_sse2;
static const char* backend = "SSE2";
#endif

static std::mt19937_64 rng(1234);
static size_t checks = 0, failures = 0;

template <typename T>
static T random_lane()
{
    const T mx = std::numeric_limits<T>::max();
    switch (rng() % 8) {
    case 0: return 0;
    case 1: return mx;
    case 2: return 1;
    case 3: return static_cast<T>(mx - 1);
    case 4: return static_cast<T>(T(1) << (rng() % (sizeof(T) * 8))); // single bit
    default: return static_cast<T>(rng());
    }
}

template <typename T>
static void check(const char* op, int lane, T got, T want)
{
    ++checks;
    if (got != want) {
        if (failures < 20)
            std::printf("FAIL u%zu %s lane %d: got %llu want %llu\n", sizeof(T) * 8, op, lane,
                        static_cast<unsigned long long>(got), static_cast<unsigned long long>(want));
        ++failures;
    }
}

template <typename T>
static void test_type(size_t rounds)
{
    using V = native_simd<T>;
    constexpr int N = V::size;
    constexpr int bits = sizeof(T) * 8;
    const T ones = static_cast<T>(~T(0));

    for (size_t r = 0; r < rounds; ++r) {
        alignas(64) T a[N], b[N], out[N];
        for (int i = 0; i < N; ++i) {
            a[i] = random_lane<T>();
            b[i] = (rng() % 4 == 0) ? a[i] : random_lane<T>(); // equal lanes are common
        }
        alignas(64) uint64_t a64[N * sizeof(T) / 8], b64[N * sizeof(T) / 8];
        std::memcpy(a64, a, sizeof(a));
        std::memcpy(b64, b, sizeof(b));
        V va(a64), vb(b64);

        auto run = [&](const char* op, V v, auto ref) {
            v.store(out);
            for (int i = 0; i < N; ++i)
                check<T>(op, i, out[i], static_cast<T>(ref(a[i], b[i])));
        };
        auto mask = [&](bool c) { return c ? ones : T(0); };

        run("load/store", va, [](T x, T) { return x; });
        run("+", va + vb, [](T x, T y) { return x + y; });
        run("-", va - vb, [](T x, T y) { return x - y; });
        run("unary -", -va, [](T x, T) { return T(0) - x; });
        run("&", va & vb, [](T x, T y) { return x & y; });
        run("|", va | vb, [](T x, T y) { return x | y; });
        run("^", va ^ vb, [](T x, T y) { return x ^ y; });
        run("~", ~va, [](T x, T) { return T(~x); });
        run("andnot", andnot(va, vb), [](T x, T y) { return T(x & ~y); });
        run("blsi", rapidfuzz::detail::blsi(va), [](T x, T) { return T(x & (T(0) - x)); });
        run("==", va == vb, [&](T x, T y) { return mask(x == y); });
        run("!=", va != vb, [&](T x, T y) { return mask(x != y); });
        run(">=", va >= vb, [&](T x, T y) { return mask(x >= y); });
        run("<=", va <= vb, [&](T x, T y) { return mask(x <= y); });
        run(">", va > vb, [&](T x, T y) { return mask(x > y); });
        run("<", va < vb, [&](T x, T y) { return mask(x < y); });

        V acc = va;
        acc += vb;
        run("+=", acc, [](T x, T y) { return x + y; });
        acc = va;
        acc -= vb;
        run("-=", acc, [](T x, T y) { return x - y; });
        acc = va;
        acc &= vb;
        run("&=", acc, [](T x, T y) { return x & y; });
        acc = va;
        acc |= vb;
        run("|=", acc, [](T x, T y) { return x | y; });
        acc = va;
        acc ^= vb;
        run("^=", acc, [](T x, T y) { return x ^ y; });

        T s = a[0];
        run("broadcast", V(s), [&](T, T) { return s; });

        for (int sh = 0; sh < bits; ++sh) {
            run("<<", va << sh, [&](T x, T) { return T(x << sh); });
            run(">>", va >> sh, [&](T x, T) { return T(x >> sh); });
        }

#if defined(RAPIDFUZZ_NEON) || defined(RAPIDFUZZ_AVX2)
        {
            /* helpers used by the vector Jaro bounds setup: max8 on values below 256, sllv with counts up
             * to the lane width */
            alignas(64) T cnt[N], small_a[N], small_b[N];
            for (int i = 0; i < N; ++i) {
                cnt[i] = static_cast<T>(rng() % (bits + 1));
                small_a[i] = static_cast<T>(a[i] & 0xFF);
                small_b[i] = static_cast<T>(b[i] & 0xFF);
            }
            V vc(cnt), sa(small_a), sb(small_b);
            sllv(va, vc).store(out);
            for (int i = 0; i < N; ++i)
                check<T>("sllv", i, out[i], cnt[i] >= bits ? T(0) : static_cast<T>(a[i] << cnt[i]));
            max8(sa, sb).store(out);
            for (int i = 0; i < N; ++i)
                check<T>("max8", i, out[i], small_a[i] > small_b[i] ? small_a[i] : small_b[i]);
        }
#endif

        auto pc = popcount(va);
        for (int i = 0; i < N; ++i) {
            T want = 0;
            for (T x = a[i]; x; x &= static_cast<T>(x - 1))
                ++want;
            check<T>("popcount", i, pc[static_cast<size_t>(i)], want);
        }
    }
}

int main()
{
    test_type<uint8_t>(20000);
    test_type<uint16_t>(20000);
    test_type<uint32_t>(20000);
    test_type<uint64_t>(20000);
    std::printf("backend %s: %zu checks, %zu failures\n", backend, checks, failures);
    return failures ? 1 : 0;
}
