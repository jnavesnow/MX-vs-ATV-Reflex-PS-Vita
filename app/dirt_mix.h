/* One patch of ground as the original's shader mixes it, into the chip's compressed format with all its smaller levels. NEON; the same code runs on the Mac (tools/dirt_test.c) */
#pragma once
#include <arm_neon.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "dirt.h"
#define DIRT_BYTES(S) (((S) * (S) * 4 / 3 - 21) / 2 & ~7) /* down to 8 x 8 */
typedef struct { const dirt_head* h; const uint32_t* pic[2][4]; } dirt_src;
typedef struct { int16x4_t w, m, a; } dirt_cell;
typedef struct { dirt_cell row[4096 / 32 + 4]; uint32_t px[64 * 64], l1[32 * 32], l2[16 * 16], l3[128 * 128], l4[64 * 64]; uint8_t out[2048]; uint16_t ux[4][1024], uy[4][1024]; } dirt_work;
static inline uint32_t dirt_order(uint32_t x, uint32_t y) { uint32_t o = 0; for (int k = 0; k < 8; k++) o |= (y >> k & 1) << (2 * k) | (x >> k & 1) << (2 * k + 1); return o; }
static inline void dirt_block(const uint32_t* p, int stride, uint8_t* out) {
    const uint8x16_t r0 = vld1q_u8((const uint8_t*)p), r1 = vld1q_u8((const uint8_t*)(p + stride)), r2 = vld1q_u8((const uint8_t*)(p + 2 * stride)), r3 = vld1q_u8((const uint8_t*)(p + 3 * stride));
    uint8x16_t hi = vmaxq_u8(vmaxq_u8(r0, r1), vmaxq_u8(r2, r3)), lo = vminq_u8(vminq_u8(r0, r1), vminq_u8(r2, r3));
    uint8x8_t h = vmax_u8(vget_low_u8(hi), vget_high_u8(hi)), l = vmin_u8(vget_low_u8(lo), vget_high_u8(lo)); h = vmax_u8(h, vreinterpret_u8_u32(vrev64_u32(vreinterpret_u32_u8(h)))); l = vmin_u8(l, vreinterpret_u8_u32(vrev64_u32(vreinterpret_u32_u8(l))));
    const uint8x8_t in = vshr_n_u8(vsub_u8(h, l), 4); h = vsub_u8(h, in); l = vadd_u8(l, in);
    const uint32_t a = vget_lane_u32(vreinterpret_u32_u8(h), 0), b = vget_lane_u32(vreinterpret_u32_u8(l), 0);
    #define R5(c) ((((c) & 255) * 31 + 127) / 255)
    #define G6(c) ((((c) >> 8 & 255) * 63 + 127) / 255)
    #define B5(c) ((((c) >> 16 & 255) * 31 + 127) / 255)
    const uint32_t c0 = R5(a) << 11 | G6(a) << 5 | B5(a), c1 = R5(b) << 11 | G6(b) << 5 | B5(b); uint32_t bits = 0;
    if (c0 != c1) { /* which of the four a pixel is by its lightness */
        #define LIGHT(c) (((c) & 255) * 77 + ((c) >> 8 & 255) * 150 + ((c) >> 16 & 255) * 29)
        const uint32_t y1 = LIGHT(a), y0 = LIGHT(b), d = y1 - y0; const uint8x16_t t1 = vdupq_n_u8((y0 + d * 5 / 6) >> 8), t2 = vdupq_n_u8((y0 + d / 2) >> 8), t3 = vdupq_n_u8((y0 + d / 6) >> 8);
        const uint8x16x2_t A = vuzpq_u8(r0, r1), B = vuzpq_u8(r2, r3), rb = vuzpq_u8(A.val[0], B.val[0]), gx = vuzpq_u8(A.val[1], B.val[1]); const uint8x16_t q[3] = {rb.val[0], gx.val[0], rb.val[1]};
        uint16x8_t yl = vmull_u8(vget_low_u8(q[0]), vdup_n_u8(77)), yh = vmull_u8(vget_high_u8(q[0]), vdup_n_u8(77)); yl = vmlal_u8(yl, vget_low_u8(q[1]), vdup_n_u8(150)); yh = vmlal_u8(yh, vget_high_u8(q[1]), vdup_n_u8(150)); yl = vmlal_u8(yl, vget_low_u8(q[2]), vdup_n_u8(29)); yh = vmlal_u8(yh, vget_high_u8(q[2]), vdup_n_u8(29));
        const uint8x16_t y = vcombine_u8(vshrn_n_u16(yl, 8), vshrn_n_u16(yh, 8)), g1 = vcgtq_u8(y, t1), g2 = vcgtq_u8(y, t2), g3 = vcgtq_u8(y, t3);
        /* 0 the light one, 2, 3, 1 the dark one */
        const uint8x16_t b0 = vorrq_u8(vmvnq_u8(g3), vbicq_u8(g3, g2)), b1 = vbicq_u8(g3, g1); static const uint8_t one[16] = {1, 4, 16, 64, 1, 4, 16, 64, 1, 4, 16, 64, 1, 4, 16, 64}; const uint8x16_t k = vld1q_u8(one);
        const uint8x16_t v = vorrq_u8(vandq_u8(b0, k), vandq_u8(b1, vshlq_n_u8(k, 1))); uint8x8_t s = vpadd_u8(vget_low_u8(v), vget_high_u8(v)); s = vpadd_u8(s, s); bits = vget_lane_u32(vreinterpret_u32_u8(s), 0);
    }
    out[0] = c0; out[1] = c0 >> 8; out[2] = c1; out[3] = c1 >> 8; memcpy(out + 4, &bits, 4);
}
static inline void dirt_half(const uint32_t* p, int n, uint32_t* o) { /* n x n into half */
    for (int y = 0; y < n; y += 2) for (int x = 0; x < n; x += 8) {
        const uint32_t *a = p + y * n + x, *b = a + n; const uint32x4x2_t u = vuzpq_u32(vld1q_u32(a), vld1q_u32(a + 4)), v = vuzpq_u32(vld1q_u32(b), vld1q_u32(b + 4));
        vst1q_u32(o + y / 2 * (n / 2) + x / 2, vreinterpretq_u32_u8(vhaddq_u8(vrhaddq_u8(vreinterpretq_u8_u32(u.val[0]), vreinterpretq_u8_u32(u.val[1])), vrhaddq_u8(vreinterpretq_u8_u32(v.val[0]), vreinterpretq_u8_u32(v.val[1]))))); }
}
static inline void dirt_pack(dirt_work* k, const uint32_t* p, int stride, int n, uint8_t* to) { /* a square of pixels whose blocks lie together */
    const int b = n / 4; for (int y = 0; y < b; y++) for (int x = 0; x < b; x++) dirt_block(p + y * 4 * stride + x * 4, stride, k->out + dirt_order(x, y) * 8); memcpy(to, k->out, b * b * 8);
}
/* patch (px, pz); raw: its bytes as unpacked, differences and all; to: DIRT_BYTES(S). rest: called now and then */
static void dirt_make(const dirt_src* s, int sharp, int px, int pz, uint8_t* raw, dirt_work* k, uint8_t* to, void (*rest)(void)) {
    const dirt_head* h = s->h; const int S = sharp ? 1024 : 512, cells = h->cells, wide = cells + 2, n = S / cells; int lg = 0; while (1 << lg < n) lg++;
    for (int y = 0; y < wide; y++) for (int i = 9; i < wide * 9; i++) raw[y * wide * 9 + i] += raw[y * wide * 9 + i - 9];
    for (int l = 0; l < 4; l++) { const double st = h->step[sharp][l], w = h->w[sharp][l]; for (int j = 0; j < 2; j++) { double at = fmod(((j ? pz : px) * (double)S + 0.5) * st, w); uint16_t* o = j ? k->uy[l] : k->ux[l]; for (int i = 0; i < S; i++, at += st) o[i] = (uint32_t)at & (h->w[sharp][l] - 1); } }
    int ms = 0, as = 0; while ((1 << ms) < h->mul) ms++; while ((1 << as) < h->add * 4) as++; /* powers of two, for the shifts; add * 4: the sum has 5 bits below the point, 2 more than what is added could fill */
    const float mf = h->mul / (1 << ms), af = h->add / (1 << as) * 4; const int16x4_t mk = vdup_n_s16((int16_t)(mf * 32767)), ak = vdup_n_s16((int16_t)(af * 32767)), mup = vdup_n_s16(ms), aup = vdup_n_s16(as - 4);
    size_t base[8]; { size_t at = 0; for (int l = 0; S >> l >= 8; l++) base[l] = at, at += (size_t)(S >> l) * (S >> l) / 2; }
    for (int Y = 0; Y < S; Y += 64) for (int X = 0; X < S; X += 64) {
        const int first = (X - n / 2) >> lg, last = (X + 63 - n / 2) >> lg; /* the cell left of the first pixel and of the last */
        for (int y = 0; y < 64; y++) {
            const int py = Y + y - n / 2, cy = py >> lg, fy = ((py - (cy << lg)) * 2 + 1) << (14 - lg); const uint8_t *r0 = raw + ((cy + 1) * wide + first + 1) * 9, *r1 = r0 + wide * 9; const int16x4_t f = vdup_n_s16(fy);
            for (int c = 0; c <= last - first + 1; c++, r0 += 9, r1 += 9) {
                #define UP(q, e) vreinterpret_s16_u16(vget_low_u16(vshll_n_u8(vreinterpret_u8_u32(vdup_n_u32((q)[e] | (q)[e + 1] << 8 | (uint32_t)(q)[e + 2] << 16)), 7)))
                #define BETWEEN(e) ({ const int16x4_t u = UP(r0, e), v = UP(r1, e); vadd_s16(u, vqrdmulh_s16(vsub_s16(v, u), f)); })
                const int16x4_t w = BETWEEN(0); k->row[c].w = vadd_s16(w, vshr_n_s16(w, 8)); k->row[c].m = vqrdmulh_s16(BETWEEN(3), mk); k->row[c].a = vqrdmulh_s16(BETWEEN(6), ak);
            }
            const uint32_t* l[4]; for (int i = 0; i < 4; i++) l[i] = s->pic[sharp][i] + (size_t)k->uy[i][Y + y] * h->w[sharp][i]; const uint16_t *u0 = k->ux[0] + X, *u1 = k->ux[1] + X, *u2 = k->ux[2] + X, *u3 = k->ux[3] + X; uint32_t* o = k->px + y * 64;
            for (int x = 0; x < 64;) {
                const int p = X + x - n / 2, c = p >> lg, in = p - (c << lg); int run = n - in; if (run > 64 - x) run = 64 - x; const dirt_cell *a = &k->row[c - first], *b = a + 1; const int16x4_t t = vdup_n_s16((in * 2 + 1) << (14 - lg)), sh = vdup_n_s16(-lg);
                #define LINE(e) const int16x4_t d##e = vsub_s16(b->e, a->e), s##e = vshl_s16(d##e, sh); int16x4_t e = vadd_s16(a->e, vqrdmulh_s16(d##e, t));
                LINE(w) LINE(m) const int16x4_t da = vsub_s16(b->a, a->a), sa = vshl_s16(da, sh); int16x4_t a_ = vadd_s16(a->a, vqrdmulh_s16(da, t));
                for (int i = 0; i < run; i++, x++) {
                    #define PX(j) vreinterpret_s16_u16(vget_low_u16(vshll_n_u8(vreinterpret_u8_u32(vdup_n_u32(l[j][u##j[x]])), 5)))
                    int16x4_t q = PX(0); q = vadd_s16(q, vqrdmulh_lane_s16(vsub_s16(PX(1), q), w, 0)); q = vadd_s16(q, vqrdmulh_lane_s16(vsub_s16(PX(2), q), w, 1)); q = vadd_s16(q, vqrdmulh_lane_s16(vsub_s16(PX(3), q), w, 2));
                    q = vqadd_s16(vqshl_s16(vqrdmulh_s16(q, m), mup), vqshl_s16(a_, aup)); o[x] = vget_lane_u32(vreinterpret_u32_u8(vqrshrun_n_s16(vcombine_s16(q, q), 5)), 0); w = vadd_s16(w, sw); m = vadd_s16(m, sm); a_ = vadd_s16(a_, sa);
                }
            }
        }
        const uint32_t b = dirt_order(X / 64, Y / 64); dirt_pack(k, k->px, 64, 64, to + base[0] + b * 2048); dirt_half(k->px, 64, k->l1); dirt_pack(k, k->l1, 32, 32, to + base[1] + b * 512); dirt_half(k->l1, 32, k->l2); dirt_pack(k, k->l2, 16, 16, to + base[2] + b * 128);
        uint32_t e[64]; dirt_half(k->l2, 16, e); dirt_pack(k, e, 8, 8, to + base[3] + b * 32); for (int y = 0; y < 8; y++) memcpy(k->l3 + (Y / 8 + y) * (S / 8) + X / 8, e + y * 8, 32); if (rest) rest();
    }
    uint32_t *a = k->l3, *b = k->l4; for (int m = S / 16, l = 4; m >= 8; m /= 2, l++) { dirt_half(a, m * 2, b); for (int y = 0; y < m; y += 8) for (int x = 0; x < m; x += 8) dirt_pack(k, b + y * m + x, m, 8, to + base[l] + dirt_order(x / 8, y / 8) * 32); uint32_t* t = a; a = b; b = t; }
}
