// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

#pragma once
#if defined(__x86_64__) && !defined(FTL_LEX_SWAR)
#include <emmintrin.h>
#elif defined(__aarch64__) && defined(__ARM_NEON) && !defined(__FTLC__) && !defined(FTL_LEX_SWAR)
#include <arm_neon.h>
#define FTL_SCAN_NEON 1
#endif

#include "support/containers.h"

namespace Ftl {

namespace ScanDetail {
#if !defined(__x86_64__) || defined(FTL_LEX_SWAR)
constexpr u64 ones = 0x0101010101010101, tops = 0x8080808080808080;
inline u64 equal_bytes(const char* p, char c) {
    u64 w;
    std::memcpy(&w, p, 8);
    w ^= ones * u8(c);
    return ~(((w & ~tops) + ~tops) | w) & tops;
}
#endif
template <int N>
inline const char* scan(const char* p, const char* e, char a, char b, char c) {
#if defined(__x86_64__) && !defined(FTL_LEX_SWAR)
    if (e - p >= 16) {
        const __m128i va = _mm_set1_epi8(a), vb = _mm_set1_epi8(b), vc = _mm_set1_epi8(c);
        do {
            __m128i w = _mm_loadu_si128(reinterpret_cast<const __m128i*>(p));
            __m128i m = _mm_cmpeq_epi8(w, va);
            if constexpr (N > 1) m = _mm_or_si128(m, _mm_cmpeq_epi8(w, vb));
            if constexpr (N > 2) m = _mm_or_si128(m, _mm_cmpeq_epi8(w, vc));
            u32 z = u32(_mm_movemask_epi8(m));
            if (z) return p + __builtin_ctz(z);
            p += 16;
        } while (e - p >= 16);
    }
#elif defined(FTL_SCAN_NEON)
    for (; e - p >= 16; p += 16) {
        uint8x16_t w = vld1q_u8(reinterpret_cast<const u8*>(p));
        uint8x16_t m = vceqq_u8(w, vdupq_n_u8(u8(a)));
        if constexpr (N > 1) m = vorrq_u8(m, vceqq_u8(w, vdupq_n_u8(u8(b))));
        if constexpr (N > 2) m = vorrq_u8(m, vceqq_u8(w, vdupq_n_u8(u8(c))));
        // SHRN keeps the middle eight bits of each pair of 00/ff bytes.
        // Each matching byte thus occupies four bits in address order.
        u64 z = vget_lane_u64(vreinterpret_u64_u8(vshrn_n_u16(vreinterpretq_u16_u8(m), 4)), 0);
        if (z) return p + std::countr_zero(z) / 4;
    }
#else
    auto hit = [&](u64 w, char x) {
        w ^= ones * u8(x);
        return (w - ones) & ~w & tops;
    };
    for (u64 w; e - p >= 8; p += 8) {
        std::memcpy(&w, p, 8);
        u64 z = hit(w, a) | (N > 1 ? hit(w, b) : 0) | (N > 2 ? hit(w, c) : 0);
        if (z) return p + std::countr_zero(z) / 8;
    }
#endif
    for (; p < e; ++p) {
        char x = *p;
        bool in = x == a || (N > 1 && x == b) || (N > 2 && x == c);
        if (in) return p;
    }
    return e;
}
}

inline const char* find_byte(const char* p, const char* e, char a) { return ScanDetail::scan<1>(p, e, a, a, a); }
inline const char* find_byte(const char* p, const char* e, char a, char b) {
    return ScanDetail::scan<2>(p, e, a, b, b);
}
inline const char* find_byte(const char* p, const char* e, char a, char b, char c) {
    return ScanDetail::scan<3>(p, e, a, b, c);
}
inline usize count_byte(const char* p, const char* e, char c) {
    usize n = 0;
#if defined(__x86_64__) && !defined(FTL_LEX_SWAR)
    const __m128i vc = _mm_set1_epi8(c), zero = _mm_setzero_si128();
    auto hits = [&](const char* q) { return _mm_cmpeq_epi8(_mm_loadu_si128(reinterpret_cast<const __m128i*>(q)), vc); };
    while (e - p >= 32) {
        const char* stop = p + min<usize>(usize(e - p) / 32, 255) * 32;
        __m128i lo = zero, hi = zero;
        for (; p < stop; p += 32) lo = _mm_sub_epi8(lo, hits(p)), hi = _mm_sub_epi8(hi, hits(p + 16));
        __m128i sums = _mm_add_epi64(_mm_sad_epu8(lo, zero), _mm_sad_epu8(hi, zero));
        n += usize(_mm_cvtsi128_si32(sums)) + usize(_mm_extract_epi16(sums, 4));
    }
#elif defined(FTL_SCAN_NEON)
    const uint8x16_t vc = vdupq_n_u8(u8(c));
    auto hits = [&](const char* q) { return vceqq_u8(vld1q_u8(reinterpret_cast<const u8*>(q)), vc); };
    while (e - p >= 32) {
        // A match is -1 per lane. Widen and sum before any byte can wrap.
        const char* stop = p + std::min<usize>(usize(e - p) / 32, 255) * 32;
        uint8x16_t lo = vdupq_n_u8(0), hi = lo;
        for (; p < stop; p += 32) lo = vsubq_u8(lo, hits(p)), hi = vsubq_u8(hi, hits(p + 16));
        n += usize(vaddlvq_u8(lo)) + usize(vaddlvq_u8(hi));
    }
#else
    constexpr u64 pairs = 0x00ff00ff00ff00ff;
    while (e - p >= 8) {
        u64 sums = 0;
        for (const char* stop = p + min<usize>(usize(e - p) / 8, 255) * 8; p < stop; p += 8)
            sums += ScanDetail::equal_bytes(p, c) >> 7;
        n += usize(((sums & pairs) + (sums >> 8 & pairs)) * 0x0001000100010001 >> 48);
    }
#endif
    return n + usize(std::count(p, e, c));
}

}
