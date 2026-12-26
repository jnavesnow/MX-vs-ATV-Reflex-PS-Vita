/* the few of ARM's vector calls that app/body.inc makes, for a processor without them; only the picture depends on these */
#pragma once
#include <stdint.h>
typedef float float32x4_t __attribute__((vector_size(16), aligned(4))); typedef int16_t int16x8_t __attribute__((vector_size(16))); typedef int8_t int8x8_t __attribute__((vector_size(8))); typedef uint8_t uint8x8_t __attribute__((vector_size(8)));
typedef struct { int8x8_t val[4]; } int8x8x4_t; typedef struct { uint8x8_t val[4]; } uint8x8x4_t;
#define VQ static inline
#define EACH for (int i = 0; i < 8; i++)
VQ int vq_16(int v) { return v > 32767 ? 32767 : v < -32768 ? -32768 : v; }
VQ float32x4_t vdupq_n_f32(float a) { float32x4_t o = {a, a, a, a}; return o; } VQ float32x4_t vld1q_f32(const float* p) { float32x4_t o = {p[0], p[1], p[2], p[3]}; return o; } VQ void vst1q_f32(float* p, float32x4_t a) { for (int i = 0; i < 4; i++) p[i] = a[i]; }
VQ float32x4_t vmulq_f32(float32x4_t a, float32x4_t b) { return a * b; } VQ float32x4_t vmulq_n_f32(float32x4_t a, float b) { return a * vdupq_n_f32(b); } VQ float32x4_t vmlaq_n_f32(float32x4_t a, float32x4_t b, float c) { return a + b * vdupq_n_f32(c); }
#define vgetq_lane_f32(a, i) ((a)[i])
VQ int8x8_t vdup_n_s8(int a) { int8x8_t o; EACH o[i] = a; return o; } VQ uint8x8_t vdup_n_u8(int a) { uint8x8_t o; EACH o[i] = a; return o; } VQ int16x8_t vdupq_n_s16(int a) { int16x8_t o; EACH o[i] = a; return o; }
VQ int8x8x4_t vld4_s8(const int8_t* p) { int8x8x4_t o; EACH for (int k = 0; k < 4; k++) o.val[k][i] = p[4 * i + k]; return o; } VQ void vst4_u8(uint8_t* p, uint8x8x4_t a) { EACH for (int k = 0; k < 4; k++) p[4 * i + k] = a.val[k][i]; }
VQ int16x8_t vmull_s8(int8x8_t a, int8x8_t b) { int16x8_t o; EACH o[i] = a[i] * b[i]; return o; } VQ int16x8_t vmlal_s8(int16x8_t a, int8x8_t b, int8x8_t c) { EACH a[i] = (int16_t)(a[i] + b[i] * c[i]); return a; }
VQ int16x8_t vqaddq_s16(int16x8_t a, int16x8_t b) { EACH a[i] = vq_16(a[i] + b[i]); return a; } VQ int16x8_t vmaxq_s16(int16x8_t a, int16x8_t b) { EACH if (b[i] > a[i]) a[i] = b[i]; return a; }
VQ int16x8_t vqdmulhq_n_s16(int16x8_t a, int16_t b) { EACH a[i] = vq_16((2 * (int64_t)a[i] * b) >> 16); return a; } VQ uint8x8_t vqmovun_s16(int16x8_t a) { uint8x8_t o; EACH o[i] = a[i] < 0 ? 0 : a[i] > 255 ? 255 : a[i]; return o; }
#undef EACH
