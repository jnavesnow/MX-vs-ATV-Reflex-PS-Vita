/* The two places the C sources need more than 64 bits. */
#pragma once
#include <stdint.h>

/* (r << rem) mod m, for r < m, without a 128-bit type (crt_math.c fprem). */
static inline uint64_t rx_shift_mod(uint64_t r, int64_t rem, uint64_t m) {
    while (rem-- > 0) {
        const int carry = (int)(r >> 63);
        r <<= 1;
        if (carry || r >= m) r -= m;
    }
    return r;
}

/* v = v * 10 mod 2^96, v as three little-endian 32-bit words (crt_printf.c digit loop). */
static inline void rx_mul10_96(uint32_t w[3]) {
    uint64_t c = 0;
    for (int i = 0; i < 3; i++) {
        c += (uint64_t)w[i] * 10u;
        w[i] = (uint32_t)c;
        c >>= 32;
    }
}
