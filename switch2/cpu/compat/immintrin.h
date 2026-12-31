// SPDX-License-Identifier: GPL-2.0-or-later
// Minimal ARM64 compatibility shim for the x86 intrinsics used in upstream
// src/graphics/grrport/grr/frame_capture.cpp so upstream code stays untouched.
#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>

#if defined(__aarch64__)

struct __m128 {
    float v[4];
};

struct __m256d {
    double v[4];
};

#define _CMP_GT_OQ 14

static inline void _mm_pause(void) {
    __asm__ volatile("yield" ::: "memory");
}

static inline uint64_t _mm_crc32_u64(uint64_t crc, uint64_t v) {
    uint32_t c = static_cast<uint32_t>(crc);
    __asm__ volatile("crc32x %w0, %w0, %x1" : "+r"(c) : "r"(v));
    return static_cast<uint64_t>(c);
}

static inline __m128 _mm_loadu_ps(const float* p) {
    __m128 r;
    std::memcpy(r.v, p, sizeof(r.v));
    return r;
}

static inline __m256d _mm256_cvtps_pd(__m128 a) {
    return __m256d{{static_cast<double>(a.v[0]), static_cast<double>(a.v[1]),
                    static_cast<double>(a.v[2]), static_cast<double>(a.v[3])}};
}

static inline __m256d _mm256_setzero_pd(void) {
    return __m256d{{0.0, 0.0, 0.0, 0.0}};
}

static inline __m256d _mm256_set1_pd(double x) {
    return __m256d{{x, x, x, x}};
}

static inline __m256d _mm256_add_pd(__m256d a, __m256d b) {
    return __m256d{{a.v[0] + b.v[0], a.v[1] + b.v[1], a.v[2] + b.v[2], a.v[3] + b.v[3]}};
}

static inline __m256d _mm256_sub_pd(__m256d a, __m256d b) {
    return __m256d{{a.v[0] - b.v[0], a.v[1] - b.v[1], a.v[2] - b.v[2], a.v[3] - b.v[3]}};
}

static inline __m256d _mm256_mul_pd(__m256d a, __m256d b) {
    return __m256d{{a.v[0] * b.v[0], a.v[1] * b.v[1], a.v[2] * b.v[2], a.v[3] * b.v[3]}};
}

static inline __m256d _mm256_max_pd(__m256d a, __m256d b) {
    return __m256d{{a.v[0] > b.v[0] ? a.v[0] : b.v[0], a.v[1] > b.v[1] ? a.v[1] : b.v[1],
                    a.v[2] > b.v[2] ? a.v[2] : b.v[2], a.v[3] > b.v[3] ? a.v[3] : b.v[3]}};
}

static inline __m256d _mm256_andnot_pd(__m256d a, __m256d b) {
    __m256d r;
    for (int i = 0; i < 4; ++i) {
        uint64_t ua, ub, ur;
        std::memcpy(&ua, &a.v[i], 8);
        std::memcpy(&ub, &b.v[i], 8);
        ur = (~ua) & ub;
        std::memcpy(&r.v[i], &ur, 8);
    }
    return r;
}

static inline __m256d _mm256_cmp_pd(__m256d a, __m256d b, int imm) {
    (void)imm;
    __m256d r;
    for (int i = 0; i < 4; ++i) {
        const uint64_t mask = (a.v[i] > b.v[i]) ? ~uint64_t{0} : uint64_t{0};
        std::memcpy(&r.v[i], &mask, 8);
    }
    return r;
}

static inline int _mm256_movemask_pd(__m256d a) {
    int m = 0;
    for (int i = 0; i < 4; ++i) {
        uint64_t u;
        std::memcpy(&u, &a.v[i], 8);
        if (u >> 63) m |= (1 << i);
    }
    return m;
}

static inline void _mm256_store_pd(double* dst, __m256d a) {
    std::memcpy(dst, a.v, sizeof(a.v));
}

#endif
