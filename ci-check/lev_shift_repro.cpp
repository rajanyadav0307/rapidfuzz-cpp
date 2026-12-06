// Reproducer: negative shift (undefined behaviour) in levenshtein_hyrroe2003_small_band.
//
// The first loop of levenshtein_hyrroe2003_small_band (Levenshtein_impl.hpp:543)
// computes shr64(x.second, j - x.first) with j < 0. For a character that is seen
// for the first time x.first is 0, so the shift amount is negative. shr64 only
// guards shifts >= 64, so this executes `uint64_t >> negative`.
//
// Path: levenshtein_distance(s1, s2, score_cutoff) with, after the common prefix
// and suffix are removed, both strings >= 65 characters and 4 <= score_cutoff <= 31.
//
// build: c++ -std=c++17 -O1 -g -fsanitize=undefined -fno-sanitize-recover=all -I<rapidfuzz-cpp> lev_shift_repro.cpp
// exit status: 0 = clean; UBSan aborts on the unchanged library
#include <rapidfuzz/distance.hpp>

#include <cstdio>
#include <string>

int main()
{
    // 100 characters; first and last character differ so nothing is stripped
    std::string s1 = "a" + std::string(98, 'x') + "b";
    std::string s2 = "c" + std::string(98, 'x') + "d";
    for (size_t i = 10; i < 90; i += 7)
        s1[i] = static_cast<char>('k' + i % 9); // a few more distinct characters

    size_t cutoff = 10;
    size_t d = rapidfuzz::levenshtein_distance(s1, s2, {1, 1, 1}, cutoff);
    size_t full = rapidfuzz::levenshtein_distance(s1, s2); // no cutoff: different code path
    size_t want = full <= cutoff ? full : cutoff + 1;
    std::printf("levenshtein_distance(cutoff=%zu) = %zu, expected %zu (uncapped distance %zu) %s\n", cutoff, d,
                want, full, d == want ? "ok" : "WRONG");

    // the same function with RecordMatrix=true, used by levenshtein_editops
    auto ops = rapidfuzz::levenshtein_editops(s1, s2, 12);
    std::printf("levenshtein_editops: %zu operations, expected %zu %s\n", ops.size(), full,
                ops.size() == full ? "ok" : "WRONG");
    return (d == want && ops.size() == full) ? 0 : 1;
}
