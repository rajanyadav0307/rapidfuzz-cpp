// Differential test for the RapidFuzz batch (SIMD) scorers.
// Every batch result is compared with the simple reference implementation in
// rapidfuzz_reference/ and with the library's own one-pair scorer.
//
// build: c++ -std=c++17 -O2 -I<rapidfuzz-cpp> difftest.cpp -o difftest
// run:   ./difftest [rounds] [seed]
#include <rapidfuzz/distance.hpp>
#include <rapidfuzz/fuzz.hpp>

#include "rapidfuzz_reference/Indel.hpp"
#include "rapidfuzz_reference/Jaro.hpp"
#include "rapidfuzz_reference/JaroWinkler.hpp"
#include "rapidfuzz_reference/LCSseq.hpp"
#include "rapidfuzz_reference/Levenshtein.hpp"
#include "rapidfuzz_reference/OSA.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <random>
#include <string>
#include <vector>

#ifndef RAPIDFUZZ_SIMD
#    error "RAPIDFUZZ_SIMD is not enabled for this target"
#endif

using Str = std::vector<uint32_t>;
static std::mt19937_64 rng;
static size_t checks = 0, failures = 0;
static std::map<std::string, size_t> failures_by_scorer;

static size_t rnd(size_t lo, size_t hi) // inclusive
{
    return std::uniform_int_distribution<size_t>(lo, hi)(rng);
}

// alphabets: tiny (many matches), letters, all bytes, wide characters (hash map path)
static Str random_str(size_t len, int alphabet)
{
    Str s(len, 0);
    for (auto& c : s) {
        switch (alphabet) {
        case 0: c = static_cast<uint32_t>('a' + rnd(0, 2)); break;
        case 1: c = static_cast<uint32_t>('a' + rnd(0, 25)); break;
        case 2: c = static_cast<uint32_t>(rnd(0, 255)); break;
        default: c = static_cast<uint32_t>(rnd(0, 3) ? rnd(0, 0x10FFFF) : 'a' + rnd(0, 3)); break;
        }
    }
    return s;
}

// s2 is often a mutated copy of an s1 entry, so close matches are common
static Str mutate(Str s, int alphabet)
{
    size_t edits = rnd(0, 4);
    for (size_t e = 0; e < edits; ++e) {
        Str c = random_str(1, alphabet);
        size_t op = rnd(0, 3);
        if (op == 0 || s.empty())
            s.insert(s.begin() + static_cast<ptrdiff_t>(rnd(0, s.size())), c[0]);
        else if (op == 1)
            s.erase(s.begin() + static_cast<ptrdiff_t>(rnd(0, s.size() - 1)));
        else if (op == 2)
            s[rnd(0, s.size() - 1)] = c[0];
        else if (s.size() > 1) {
            size_t i = rnd(0, s.size() - 2);
            std::swap(s[i], s[i + 1]);
        }
    }
    return s;
}

static void fail(const char* what, int maxlen, size_t i, double got, double want)
{
    if (failures < 20)
        std::printf("FAIL %s<%d> index %zu: got %.10f want %.10f\n", what, maxlen, i, got, want);
    ++failures;
    ++failures_by_scorer[std::string(what) + "<" + std::to_string(maxlen) + ">"];
}

static void expect_eq(const char* what, int maxlen, size_t i, double got, double want)
{
    ++checks;
    if (std::fabs(got - want) > 1e-9) fail(what, maxlen, i, got, want);
}

template <int MaxLen>
static void round_trip()
{
    int alphabet = static_cast<int>(rnd(0, 3));
    size_t count = rnd(1, 70); // partial vectors as well as several full ones
    std::vector<Str> s1(count);
    for (auto& s : s1)
        s = random_str(rnd(0, MaxLen), alphabet);

    // short s2 and s2 longer than the lane width (separate code path in Jaro)
    Str s2 = rnd(0, 2) ? mutate(s1[rnd(0, count - 1)], alphabet) : random_str(rnd(0, 300), alphabet);
    size_t cutoff = rnd(0, 3) ? std::numeric_limits<size_t>::max() : rnd(0, MaxLen);

    namespace rx = rapidfuzz::experimental;
    namespace fx = rapidfuzz::fuzz::experimental;

    rx::MultiLevenshtein<MaxLen> lev(count);
    rx::MultiLCSseq<MaxLen> lcs(count);
    rx::MultiIndel<MaxLen> indel(count);
    rx::MultiOSA<MaxLen> osa(count);
    rx::MultiJaro<MaxLen> jaro(count);
    rx::MultiJaroWinkler<MaxLen> jw(count);
    fx::MultiRatio<MaxLen> ratio(count);
    for (const auto& s : s1) {
        lev.insert(s);
        lcs.insert(s);
        indel.insert(s);
        osa.insert(s);
        jaro.insert(s);
        jw.insert(s);
        ratio.insert(s);
    }

    std::vector<size_t> r_lev(lev.result_count()), r_lcs(lcs.result_count()), r_indel(indel.result_count()),
        r_osa(osa.result_count());
    std::vector<double> r_jaro(jaro.result_count()), r_jw(jw.result_count()), r_ratio(ratio.result_count()),
        r_nlev(lev.result_count());
    lev.distance(r_lev.data(), r_lev.size(), s2, cutoff);
    lev.normalized_similarity(r_nlev.data(), r_nlev.size(), s2);
    lcs.similarity(r_lcs.data(), r_lcs.size(), s2);
    indel.distance(r_indel.data(), r_indel.size(), s2, cutoff);
    osa.distance(r_osa.data(), r_osa.size(), s2, cutoff);
    jaro.similarity(r_jaro.data(), r_jaro.size(), s2);
    jw.similarity(r_jw.data(), r_jw.size(), s2);
    ratio.similarity(r_ratio.data(), r_ratio.size(), s2);

    auto capped = [&](size_t d) { return d > cutoff ? cutoff + 1 : d; };
    for (size_t i = 0; i < count; ++i) {
        const Str& a = s1[i];
        expect_eq("levenshtein_distance", MaxLen, i, double(r_lev[i]),
                  double(capped(rapidfuzz_reference::levenshtein_distance(a, s2))));
        expect_eq("levenshtein_normalized_similarity", MaxLen, i, r_nlev[i],
                  rapidfuzz::levenshtein_normalized_similarity(a, s2));
        expect_eq("lcs_seq_similarity", MaxLen, i, double(r_lcs[i]),
                  double(rapidfuzz_reference::lcs_seq_similarity(a, s2)));
        expect_eq("indel_distance", MaxLen, i, double(r_indel[i]),
                  double(capped(rapidfuzz_reference::indel_distance(a, s2))));
        expect_eq("osa_distance", MaxLen, i, double(r_osa[i]),
                  double(capped(rapidfuzz_reference::osa_distance(a, s2))));
        expect_eq("jaro_similarity", MaxLen, i, r_jaro[i], rapidfuzz_reference::jaro_similarity(a, s2));
        expect_eq("jaro_winkler_similarity", MaxLen, i, r_jw[i],
                  rapidfuzz_reference::jaro_winkler_similarity(a, s2));
        expect_eq("fuzz_ratio", MaxLen, i, r_ratio[i], rapidfuzz::fuzz::ratio(a, s2));
    }

    // plain char strings with bytes >= 128: char is signed on x86 but unsigned on AArch64
    if (alphabet == 2) {
        std::vector<std::string> c1(count);
        for (size_t i = 0; i < count; ++i)
            for (uint32_t ch : s1[i])
                c1[i].push_back(static_cast<char>(ch));
        std::string c2;
        for (uint32_t ch : s2)
            c2.push_back(static_cast<char>(ch));

        rx::MultiLevenshtein<MaxLen> clev(count);
        rx::MultiJaro<MaxLen> cjaro(count);
        for (const auto& s : c1) {
            clev.insert(s);
            cjaro.insert(s);
        }
        std::vector<size_t> rc_lev(clev.result_count());
        std::vector<double> rc_jaro(cjaro.result_count());
        clev.distance(rc_lev.data(), rc_lev.size(), c2);
        cjaro.similarity(rc_jaro.data(), rc_jaro.size(), c2);
        for (size_t i = 0; i < count; ++i) {
            expect_eq("levenshtein_distance(char)", MaxLen, i, double(rc_lev[i]),
                      double(rapidfuzz_reference::levenshtein_distance(c1[i], c2)));
            expect_eq("jaro_similarity(char)", MaxLen, i, rc_jaro[i],
                      rapidfuzz_reference::jaro_similarity(c1[i], c2));
        }
    }
}

int main(int argc, char** argv)
{
    size_t rounds = argc > 1 ? std::strtoull(argv[1], nullptr, 10) : 20000;
    uint64_t seed = argc > 2 ? std::strtoull(argv[2], nullptr, 10) : 42;
    rng.seed(seed);

#if defined(RAPIDFUZZ_NEON)
    const char* backend = "NEON";
#elif defined(RAPIDFUZZ_AVX2)
    const char* backend = "AVX2";
#else
    const char* backend = "SSE2";
#endif

    for (size_t r = 0; r < rounds; ++r) {
        round_trip<8>();
        round_trip<16>();
        round_trip<32>();
        round_trip<64>();
    }
    std::printf("backend %s, seed %llu, rounds %zu: %zu checks, %zu failures\n", backend,
                static_cast<unsigned long long>(seed), rounds, checks, failures);
    for (const auto& f : failures_by_scorer)
        std::printf("  %zu failures in %s\n", f.second, f.first.c_str());
    return failures ? 1 : 0;
}
