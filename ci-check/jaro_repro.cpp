// Reproducer: wrong MultiJaro scores from a strict-aliasing violation.
//
// jaro_similarity_prepare_bound_short_s2 (SSE2 path) fills std::array<VecType, N>
// with the search-window masks and then loads them through a uint64_t pointer:
//     native_simd<VecType>(reinterpret_cast<uint64_t*>(boundMask_.data()))
// simd_sse2.hpp load() reads p[0] and p[1] as uint64_t. For VecType uint16_t or
// uint32_t this reads uint16_t/uint32_t objects through a uint64_t lvalue, which is
// undefined behaviour. GCC 14 at -O2 then loads stale stack data instead of the
// masks. Whatever the stack held before decides the result, so this program first
// leaves a known value in the stack.
//
// build: g++ -std=c++17 -O2 -I<rapidfuzz-cpp> jaro_repro.cpp -o jaro_repro
// exit status 0 = all results correct, 1 = wrong results
#include <rapidfuzz/distance.hpp>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

// leave a known byte pattern in the stack area the next call will use
__attribute__((noinline)) static void fill_stack(unsigned char value)
{
    volatile unsigned char buf[16384];
    for (size_t i = 0; i < sizeof(buf); ++i)
        buf[i] = value;
}

template <int MaxLen>
__attribute__((noinline)) static int check(const char* label, unsigned char stack_value)
{
    const std::vector<std::string> s1 = {"MARTHA", "DIXON", "JELLYFISH", "DWAYNE", "ABCVWXYZ", "CRATE", "DUANE"};
    const std::string s2 = "MARHTA DUANE";

    rapidfuzz::experimental::MultiJaro<MaxLen> scorer(s1.size());
    for (const auto& s : s1)
        scorer.insert(s);
    std::vector<double> res(scorer.result_count());

    fill_stack(stack_value);
    scorer.similarity(res.data(), res.size(), s2);

    int bad = 0;
    for (size_t i = 0; i < s1.size(); ++i) {
        double want = rapidfuzz::jaro_similarity(s1[i], s2);
        bool ok = std::fabs(res[i] - want) < 1e-9;
        if (!ok) ++bad;
        std::printf("  %-10s MultiJaro<%d> stack=0x%02x  %-9s vs \"%s\": batch %.4f one-pair %.4f %s\n", label,
                    MaxLen, stack_value, s1[i].c_str(), s2.c_str(), res[i], want, ok ? "ok" : "WRONG");
    }
    return bad;
}

int main()
{
#if defined(RAPIDFUZZ_AVX2)
    std::printf("backend AVX2\n");
#elif defined(RAPIDFUZZ_SSE2)
    std::printf("backend SSE2\n");
#elif defined(RAPIDFUZZ_NEON)
    std::printf("backend NEON\n");
#else
    std::printf("no SIMD backend\n");
    return 2;
#endif
    int bad = 0;
    for (unsigned char v : {0x00, 0xff}) {
        bad += check<16>("uint16", v);
        bad += check<32>("uint32", v);
    }
    std::printf("%d wrong results\n", bad);
    return bad ? 1 : 0;
}
