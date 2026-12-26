/* The game's ocean height map (FUN_007ea9e0 spectrum, FUN_007eb4a0 update), after OpenReflex's ReflexWater.Ocean: a Phillips
 * spectrum with wind (-18, 0), Gaussian numbers from the C runtime's rand() seeded 1, a 64 x 64 FFT. */
#include <math.h>
#include "waves.h"

#define N WAVES_N
static float g_omega[N * N], g_h0r[N * N], g_h0i[N * N], g_re[N * N], g_im[N * N], g_range;
static uint32_t g_seed;
static int g_made;

static int crt_rand(void) {
    g_seed = g_seed * 214013u + 2531011u;
    return (int)((g_seed >> 16) & 0x7fff);
}
static float gauss(void) {
    int a;
    do a = crt_rand(); while (a == 0);
    const int b = crt_rand();
    return cosf(b * 3.051851e-05f * 6.2831855f) * sqrtf(logf(a * 3.051851e-05f) * -2.0f);
}

static void generate(void) {
    const int h = N / 2;
    const float windx = -18.0f, windy = 0.0f, w2 = windx * windx + windy * windy, L = w2 * 0.0310559f;
    const float wx = windx / sqrtf(w2), wy = windy / sqrtf(w2);
    g_seed = 1;
    for (int R = 0; R < N; R++)
        for (int C = 0; C < N; C++) {
            const int r = (R + h) % N, c = (C + h) % N, i = ((r + h) % N) * N + (c + h) % N;
            float kx = 0, ky = 0;
            if (!((r == 0 && c == h) || (c == 0 && r == h) || (c == h && r == h)))
                kx = (c - h) * (1.0f / N) * 6.2831855f, ky = (r - h) * (1.0f / N) * 6.2831855f;
            float kl = kx * kx + ky * ky, nx = 0, ny = 0;
            if (kl != 0) kl = sqrtf(kl), nx = kx / kl, ny = ky / kl;
            g_omega[i] = sqrtf(kl * 32.2f);
            float kk = kl;
            if (kk > 0) {
                float d = ny * wy + nx * wx + 1.5f;
                kk *= d > 1 ? 1 : d;
            }
            const float k4 = (float)pow(kk, 4.0);
            g_h0r[i] = g_h0i[i] = 0;
            if (k4 == 0) continue;
            const float e = (float)exp(-1.0 / (float)pow(kk * L, 2.0)), dir = (float)pow(ny * wy + nx * wx, 2.0);
            const float sp = sqrtf(e / k4 * dir * 5e-06f);
            const float g1 = gauss(), g2 = gauss();
            g_h0r[i] = sp * 0.70710677f * g1;
            g_h0i[i] = sp * 0.70710677f * g2;
        }
}

static void fft1(float* re, float* im) {
    float c = -1, s = 0;
    for (int span = 1; span < N; span *= 2) {
        float wr = 1, wi = 0;
        for (int k = 0; k < span; k++) {
            for (int i = k; i < N; i += 2 * span) {
                const int j = i + span;
                const float ti = re[j] * wi + im[j] * wr, tr = re[j] * wr - im[j] * wi;
                re[j] = re[i] - tr, im[j] = im[i] - ti;
                re[i] += tr, im[i] += ti;
            }
            const float a = wr * c - wi * s, b = wr * s + wi * c;
            wr = a, wi = b;
        }
        const float nc = sqrtf((c + 1) * 0.5f), ns = sqrtf((1 - c) * 0.5f);
        c = nc, s = ns;
    }
}

static void heights(float t) {
    for (int r = 0; r < N; r++)
        for (int c = 0; c < N; c++) {
            const int i = r * N + c, m = ((N - r) % N) * N + (N - c) % N;
            const float cs = cosf(g_omega[i] * t), sn = sinf(g_omega[i] * t);
            const float C = g_h0r[i], D = g_h0i[i], Cm = g_h0r[m], Dm = g_h0i[m];
            g_re[i] = (cs * Cm + sn * Dm) + (sn * D + cs * C);
            g_im[i] = (sn * Cm - cs * Dm) + (cs * D - sn * C);
        }
    int rev[N];
    for (int i = 0; i < N; i++) {
        rev[i] = 0;
        for (int b = 0; b < 6; b++)
            if (i & (1 << b)) rev[i] |= 1 << (5 - b);
    }
    float lr[N], li[N];
    for (int r = 0; r < N; r++) {
        for (int c = 0; c < N; c++) lr[rev[c]] = g_re[r * N + c], li[rev[c]] = g_im[r * N + c];
        fft1(lr, li);
        for (int c = 0; c < N; c++) g_re[r * N + c] = lr[c], g_im[r * N + c] = li[c];
    }
    for (int c = 0; c < N; c++) {
        for (int r = 0; r < N; r++) lr[rev[r]] = g_re[r * N + c], li[rev[r]] = g_im[r * N + c];
        fft1(lr, li);
        for (int r = 0; r < N; r++) g_re[r * N + c] = lr[r], g_im[r * N + c] = li[r];
    }
    for (int i = 0; i < N * N; i++) g_re[i] *= 0.2f;
}

float waves_range(void) {
    if (!g_made) {
        g_made = 1;
        generate();
        heights(0);
        for (int y = 0; y < N; y++)
            for (int x = 0; x < N; x++) {
                const float h = fabsf(g_re[y * N + x]);
                const float u = fabsf(g_re[y * N + (x + 1) % N] - g_re[y * N + (x + N - 1) % N]);
                const float v = fabsf(g_re[((y + 1) % N) * N + x] - g_re[((y + N - 1) % N) * N + x]);
                const float m = h > u ? (h > v ? h : v) : (u > v ? u : v);
                if (m > g_range) g_range = m;
            }
        g_range *= 1.5f;
        if (g_range <= 0) g_range = 1;
    }
    return g_range;
}

static uint8_t pack(float v) {
    const float b = (v / (2 * g_range) + 0.5f) * 255.0f + 0.5f;
    return (uint8_t)(b < 0 ? 0 : b > 255 ? 255 : b);
}

void waves_update(float time, uint8_t rgb[N * N * 3]) {
    waves_range();
    heights(time);
    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++) {
            uint8_t* o = rgb + 3 * (y * N + x);
            o[0] = pack(g_re[y * N + (x + 1) % N] - g_re[y * N + (x + N - 1) % N]);
            o[1] = pack(g_re[((y + 1) % N) * N + x] - g_re[((y + N - 1) % N) * N + x]);
            o[2] = pack(g_re[y * N + x]);
        }
}
