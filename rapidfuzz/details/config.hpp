/* SPDX-License-Identifier: MIT */
/* Copyright © 2020 Max Bachmann */

#pragma once

#if ((defined(_MSVC_LANG) && _MSVC_LANG >= 201703L) || __cplusplus >= 201703L)
#    define RAPIDFUZZ_DEDUCTION_GUIDES
#endif

/* older versions of msvc have bugs in their if constexpr support
 * see https://github.com/rapidfuzz/rapidfuzz-cpp/issues/122
 * since we don't know the exact version this was fixed in, use the earliest we could test
 */
#if defined(_MSC_VER) && _MSC_VER < 1920
#    define RAPIDFUZZ_IF_CONSTEXPR_AVAILABLE 0
#    define RAPIDFUZZ_IF_CONSTEXPR if
#elif ((defined(_MSVC_LANG) && _MSVC_LANG >= 201703L) || __cplusplus >= 201703L)
#    define RAPIDFUZZ_DEDUCTION_GUIDES
#    define RAPIDFUZZ_IF_CONSTEXPR_AVAILABLE 1
#    define RAPIDFUZZ_IF_CONSTEXPR if constexpr
#else
#    define RAPIDFUZZ_IF_CONSTEXPR_AVAILABLE 0
#    define RAPIDFUZZ_IF_CONSTEXPR if
#endif

#if defined(_MSC_VER) && !defined(__clang__) && _MSC_VER < 1910
#    define RAPIDFUZZ_CONSTEXPR_CXX14 inline
#elif ((defined(_MSVC_LANG) && _MSVC_LANG >= 201402L) || __cplusplus >= 201402L)
#    define RAPIDFUZZ_CONSTEXPR_CXX14 constexpr
#else
#    define RAPIDFUZZ_CONSTEXPR_CXX14 inline
#endif

/* Forces inlining of small helpers in hot loops. MSVC otherwise does not inline unroll, then keeps the
 * interleaved vectors in memory and calls a function for every character.
 * Only for functions that are already inline; place it after inline or constexpr */
#if defined(_MSC_VER) && !defined(__clang__)
#    define RAPIDFUZZ_FORCE_INLINE __forceinline
#elif defined(__GNUC__)
#    define RAPIDFUZZ_FORCE_INLINE __attribute__((always_inline))
#else
#    define RAPIDFUZZ_FORCE_INLINE
#endif

/* Forces inlining of the calls in the next statement. Used to inline the lambdas passed to unroll, which
 * MSVC otherwise leaves as calls when a loop body gets large. Accepted in C++14 and C++17 since MSVC 19.37 */
#if defined(_MSC_VER) && !defined(__clang__) && _MSC_VER >= 1937
#    define RAPIDFUZZ_FORCE_INLINE_CALLS [[msvc::forceinline_calls]]
#else
#    define RAPIDFUZZ_FORCE_INLINE_CALLS
#endif
