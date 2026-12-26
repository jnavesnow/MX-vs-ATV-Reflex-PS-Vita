#include "../../shield-port/android/ground.c"
#include "bake.h"
#include <pthread.h>
#define T 512
static pack_head* H; static const float* Z; static int N; static float SP; static uint8_t** OUT[4]; static uint8_t* LIT; static _Atomic int next_tile;
static int lot; /* the practice lot is drawn while an event's art loads beside it: 512 pixels a tile only where it is ridden */
static int first_level(int t) { if (!lot) return 0; const int nt = H->tiles, x = t % nt, y = t / nt, d = abs(2 * x + 1 - nt) > abs(2 * y + 1 - nt) ? abs(2 * x + 1 - nt) : abs(2 * y + 1 - nt); return d < 6 ? 0 : d < 10 ? 1 : 2; }
static float mixf(float a, float b, float t) { return a + (b - a) * t; }
static void shade(float u, float v, float px_world, int detail, float o[3]) {
    float top[4], w[4], a[4], b[4], cl[4];
    texel(g_tex[0], 0, u, v, 0, top);
    if (detail) {
        float det[3], red[3];
        const float rep = px_world / H->world; /* detail texels one pixel covers picks the level */
        #define DET(k, out) do { const gl_tex* x = &g_gltex[g_tex[k]]; const float n = rep * g_tile[(k) - 1] * x->w * 0.63f; int l = n > 1 ? (int)(log2f(n) + 0.5f) : 0; if (l >= x->levels) l = x->levels - 1; \
            texel(g_tex[k], l, u * g_tile[(k) - 1], v * g_tile[(k) - 1], 1, out); } while (0)
        texel(g_tex[5], 0, u, v, 0, w); texel(g_tex[6], 0, u, v, 0, cl);
        DET(2, b); memcpy(red, b, 12); DET(1, a); for (int k = 0; k < 3; k++) det[k] = mixf(a[k], red[k], w[0]);
        DET(3, b); for (int k = 0; k < 3; k++) det[k] = mixf(det[k], b[k], w[1]);
        DET(4, b); for (int k = 0; k < 3; k++) det[k] = mixf(det[k], b[k], w[2]);
        const float m = fminf(2 * cl[3], 1), ad = fminf(fmaxf(cl[3] - 0.5f, 0), 1);
        for (int k = 0; k < 3; k++) top[k] = (det[k] + 0.25f * cl[k]) * m + ad;
    }
    /* the light of the height samples, between them */
    float c = u * (N - 1), r = v * (N - 1); int c0 = c, r0 = r; if (c0 > N - 2) c0 = N - 2; if (r0 > N - 2) r0 = N - 2; c -= c0; r -= r0;
    const uint8_t *p = LIT + (r0 * N + c0) * 4, *q = p + N * 4;
    for (int k = 0; k < 3; k++) o[k] = top[k] * mixf(mixf(p[k], p[4 + k], c), mixf(q[k], q[4 + k], c), r) / 127.5f * g_expo;
}
static void* work(void* a) {
    const int nt = H->tiles;
    for (int t; (t = next_tile++) < nt * nt;)
        for (int l = first_level(t); l < 4; l++) { /* the far levels take the top-down map alone, as the game does at a distance */
            const int s = T >> l; uint8_t* o = OUT[l][t] = malloc((size_t)s * s * 4);
            for (int y = 0; y < s; y++) for (int x = 0; x < s; x++, o += 4) {
                const float u = (t % nt + (x + 0.5f) / s) / nt, v = (t / nt + (y + 0.5f) / s) / nt; float c[3];
                shade(u, v, H->world / nt / s, l < 3, c);
                for (int k = 0; k < 3; k++) o[k] = c[k] >= 1 ? 255 : c[k] <= 0 ? 0 : c[k] * 255 + 0.5f;
                o[3] = 255;
            }
        }
    return a;
}
void export_ground(pack_head* h, uint32_t* tile_tex, const float* heights, int n, float spacing) {
    lot = !strcmp(h->level, "UI_Compound"); H = h; Z = heights; N = n; SP = spacing;
    LIT = malloc((size_t)n * n * 4);
    for (int r = 0; r < n; r++) for (int c = 0; c < n; c++) {
        const int l = c ? c - 1 : 0, e = c < n - 1 ? c + 1 : c, u = r ? r - 1 : 0, d = r < n - 1 ? r + 1 : r;
        ground_vertex(c, r, Z[r * n + l] - Z[r * n + e], Z[d * n + c] - Z[u * n + c], SP, 0.5f, LIT + (r * n + c) * 4);
    }
    const int nt = h->tiles; for (int l = 0; l < 4; l++) OUT[l] = calloc((size_t)nt * nt, sizeof(uint8_t*));
    pthread_t th[10]; for (int i = 0; i < 10; i++) pthread_create(&th[i], NULL, work, NULL); for (int i = 0; i < 10; i++) pthread_join(th[i], NULL);
    for (int t = 0; t < nt * nt; t++) { const int f = first_level(t); uint8_t* l[4]; for (int k = f; k < 4; k++) l[k - f] = OUT[k][t]; tile_tex[t] = pack_pixels(T >> f, T >> f, l, 4 - f, 0); }
    memcpy(h->fog, g_fog, 16); memcpy(h->fog0, g_fc0, 12); memcpy(h->fog1, g_fc1, 12);
}
