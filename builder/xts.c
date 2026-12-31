/* SPDX-License-Identifier: GPL-2.0-or-later */
/* AES-128-XTS decryption (FIPS 197, IEEE 1619), which Python's library does not have, for unpack.py.
 * It needs no C library, so that one build of it loads into any Python of its system. */
#include <stdint.h>

#ifdef _WIN32
#define API __declspec(dllexport)
#else
#define API __attribute__((visibility("default")))
#endif

static uint8_t box[256], back[256];
static uint32_t inverse[4][256];

static uint8_t times2(uint8_t x) { return (uint8_t)(x << 1 ^ (x >> 7) * 0x1b); }
static uint8_t times(uint8_t a, uint8_t b) {
    uint8_t r = 0;
    for (; b; b >>= 1, a = times2(a)) if (b & 1) r ^= a;
    return r;
}
static uint32_t turn(uint32_t x, int n) { return x << n | x >> (32 - n); }

/* Once, before the first use. */
API void xts_start(void) {
    uint8_t p = 1, q = 1;
    do { /* p runs through all numbers but 0, q is 1 / p */
        p = (uint8_t)(p ^ times2(p));
        q ^= (uint8_t)(q << 1); q ^= (uint8_t)(q << 2); q ^= (uint8_t)(q << 4);
        if (q & 0x80) q ^= 0x09;
        const uint32_t w = q | (uint32_t)q << 8;
        box[p] = (uint8_t)(q ^ w >> 7 ^ w >> 6 ^ w >> 5 ^ w >> 4 ^ 0x63);
    } while (p != 1);
    box[0] = 0x63;
    for (int i = 0; i < 256; ++i) back[box[i]] = (uint8_t)i;
    for (int i = 0; i < 256; ++i) {
        const uint8_t s = back[i];
        inverse[0][i] = times(s, 14) | (uint32_t)times(s, 9) << 8 | (uint32_t)times(s, 13) << 16 | (uint32_t)times(s, 11) << 24;
        for (int k = 1; k < 4; ++k) inverse[k][i] = turn(inverse[0][i], 8 * k);
    }
}

static uint32_t load(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static void store(uint8_t *p, uint32_t x) { p[0] = (uint8_t)x; p[1] = (uint8_t)(x >> 8); p[2] = (uint8_t)(x >> 16); p[3] = (uint8_t)(x >> 24); }
static uint32_t boxed(uint32_t x) {
    return box[x & 255] | (uint32_t)box[x >> 8 & 255] << 8 | (uint32_t)box[x >> 16 & 255] << 16 | (uint32_t)box[x >> 24] << 24;
}

static void expand(const uint8_t key[16], uint32_t k[44]) {
    uint8_t round = 1;
    for (int i = 0; i < 4; ++i) k[i] = load(key + 4 * i);
    for (int i = 4; i < 44; ++i) {
        uint32_t x = k[i - 1];
        if (i % 4 == 0) { x = boxed(turn(x, 24)) ^ round; round = times2(round); }
        k[i] = k[i - 4] ^ x;
    }
}

static void encrypt(const uint32_t k[44], uint8_t b[16]) {
    for (int i = 0; i < 4; ++i) store(b + 4 * i, load(b + 4 * i) ^ k[i]);
    for (int r = 1; r <= 10; ++r) {
        uint8_t t[16];
        for (int i = 0; i < 16; ++i) t[i] = box[b[(i + 4 * (i % 4)) % 16]];
        for (int c = 0; c < 4; ++c) {
            uint8_t *x = t + 4 * c;
            const uint8_t all = x[0] ^ x[1] ^ x[2] ^ x[3], first = x[0];
            if (r < 10) {
                x[0] ^= all ^ times2(x[0] ^ x[1]);
                x[1] ^= all ^ times2(x[1] ^ x[2]);
                x[2] ^= all ^ times2(x[2] ^ x[3]);
                x[3] ^= all ^ times2(x[3] ^ first);
            }
            store(b + 4 * c, load(x) ^ k[4 * r + c]);
        }
    }
}

/* Decrypts count sectors of 4096 bytes in place. */
API void xts_decrypt(uint8_t *data, uint64_t sector, uint64_t count, const uint8_t data_key[16], const uint8_t tweak_key[16]) {
    uint32_t e[44], d[44], tk[44];
    expand(data_key, e);
    expand(tweak_key, tk);
    for (int r = 0; r < 11; ++r) /* the equivalent inverse cipher's key */
        for (int c = 0; c < 4; ++c) {
            const uint32_t x = e[4 * (10 - r) + c], s = boxed(x);
            d[4 * r + c] = r && r < 10 ? inverse[0][s & 255] ^ inverse[1][s >> 8 & 255] ^ inverse[2][s >> 16 & 255] ^ inverse[3][s >> 24] : x;
        }
    for (; count; --count, ++sector) {
        uint8_t first[16] = {0};
        for (int i = 0; i < 8; ++i) first[i] = (uint8_t)(sector >> 8 * i);
        encrypt(tk, first);
        uint32_t t[4] = {load(first), load(first + 4), load(first + 8), load(first + 12)};
        for (int n = 0; n < 256; ++n, data += 16) {
            uint32_t s[4], u[4];
            for (int i = 0; i < 4; ++i) s[i] = load(data + 4 * i) ^ t[i] ^ d[i];
            for (int r = 1; r < 10; ++r) {
                for (int i = 0; i < 4; ++i)
                    u[i] = inverse[0][s[i] & 255] ^ inverse[1][s[(i + 3) & 3] >> 8 & 255] ^ inverse[2][s[(i + 2) & 3] >> 16 & 255] ^
                           inverse[3][s[(i + 1) & 3] >> 24] ^ d[4 * r + i];
                for (int i = 0; i < 4; ++i) s[i] = u[i];
            }
            for (int i = 0; i < 4; ++i)
                store(data + 4 * i, (back[s[i] & 255] | (uint32_t)back[s[(i + 3) & 3] >> 8 & 255] << 8 | (uint32_t)back[s[(i + 2) & 3] >> 16 & 255] << 16 |
                                     (uint32_t)back[s[(i + 1) & 3] >> 24] << 24) ^ d[40 + i] ^ t[i]);
            const uint32_t carry = t[3] >> 31;
            for (int i = 3; i; --i) t[i] = t[i] << 1 | t[i - 1] >> 31;
            t[0] = t[0] << 1 ^ carry * 0x87;
        }
    }
}
