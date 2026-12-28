#include "ground.c"
#include "bake.h"
#include <pthread.h>
#include <time.h>
#include <unistd.h>
#include <zlib.h>
#ifdef __ARM_NEON
#include "../app/dirt_mix.h"
#else
#include "../app/dirt.h"
#endif
#define T 512
static pack_head* H; static const float* Z; static int N; static float SP; static uint8_t** OUT[4]; static uint8_t* LIT; static _Atomic int next_tile;
static int lot; /* the practice lot is drawn while an event's art loads beside it: 512 pixels a tile only where it is ridden */
static int first_level(int t) { if (!lot) return 0; const int nt = H->tiles, x = t % nt, y = t / nt, d = abs(2 * x + 1 - nt) > abs(2 * y + 1 - nt) ? abs(2 * x + 1 - nt) : abs(2 * y + 1 - nt); return d < 6 ? 0 : d < 10 ? 1 : 2; }
static float mixf(float a, float b, float t) { return a + (b - a) * t; }
static void layers(float px_world, int lv[5]) { /* detail texels one pixel covers picks the level */
    const float rep = px_world / H->world; for (int k = 1; k < 5; k++) { const gl_tex* x = &g_gltex[g_tex[k]]; const float n = rep * g_tile[k - 1] * x->w * 0.63f; int l = n > 1 ? (int)(log2f(n) + 0.5f) : 0; if (l >= x->levels) l = x->levels - 1; lv[k] = l; }
}
static void shade(float u, float v, const int* lv, int detail, float o[3]) {
    float top[4], w[4], a[4], b[4], cl[4];
    texel(g_tex[0], 0, u, v, 0, top);
    if (detail) {
        float det[3], red[3];
        #define DET(k, out) texel(g_tex[k], lv[k], u * g_tile[(k) - 1], v * g_tile[(k) - 1], 1, out)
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
            const int s = T >> l; int lv[5]; layers(H->world / nt / s, lv); uint8_t* o = OUT[l][t] = malloc((size_t)s * s * 4);
            for (int y = 0; y < s; y++) for (int x = 0; x < s; x++, o += 4) {
                const float u = (t % nt + (x + 0.5f) / s) / nt, v = (t / nt + (y + 0.5f) / s) / nt; float c[3];
                shade(u, v, lv, l < 3, c);
                for (int k = 0; k < 3; k++) o[k] = c[k] >= 1 ? 255 : c[k] <= 0 ? 0 : c[k] * 255 + 0.5f;
                o[3] = 255;
            }
        }
    return a;
}
/* DIRT=<file>: what the sharper dirt near the rider is mixed from (app/dirt.h), and nothing else; DIRT_LOOK=<file.ppm>,<patch>,<patch>: one patch as the Vita makes it beside the exact one */
#define CELLS 32
static float (*CM)[9]; static dirt_head D; static uint8_t** Q; static uint32_t* QN; static uint8_t* CELL;
static void* dirt_cells(void* a) {
    for (int z; (z = next_tile++) < N - 1;) for (int x = 0; x < N - 1; x++) {
        const float u = (x + 0.5f) / (N - 1), v = (z + 0.5f) / (N - 1); float w[4], cl[4], *o = CM[z * (N - 1) + x]; texel(g_tex[5], 0, u, v, 0, w); texel(g_tex[6], 0, u, v, 0, cl);
        const float m = fminf(2 * cl[3], 1), ad = fminf(fmaxf(cl[3] - 0.5f, 0), 1); const uint8_t *p = LIT + (z * N + x) * 4, *q = p + N * 4;
        for (int k = 0; k < 3; k++) { const float l = (p[k] + p[4 + k] + q[k] + q[4 + k]) / 4.0f / 127.5f * g_expo; o[k] = w[k]; o[3 + k] = m * l; o[6 + k] = (0.25f * cl[k] * m + ad) * l; }
    }
    return a;
}
static void dirt_raw(int t, uint8_t* o) { /* a patch's bytes, before the differences */
    const int px = t % D.side, pz = t / D.side, n = N - 1;
    for (int z = -1; z <= CELLS; z++) for (int x = -1; x <= CELLS; x++, o += 9) { int c = px * CELLS + x, r = pz * CELLS + z; c = c < 0 ? 0 : c >= n ? n - 1 : c; r = r < 0 ? 0 : r >= n ? n - 1 : r; memcpy(o, CELL + ((size_t)r * n + c) * 9, 9); }
}
#ifndef PACK /* how hard zlib tries: 7 takes a seventh of the time of 9, for a hundredth more bytes */
#define PACK 9
#endif
static void* dirt_patches(void* a) {
    enum { W = (CELLS + 2) * 9 }; static __thread uint8_t raw[W * (CELLS + 2)];
    for (uint32_t t; (t = next_tile++) < D.side * D.side;) {
        dirt_raw(t, raw); for (int y = 0; y < CELLS + 2; y++) for (int i = W - 1; i >= 9; i--) raw[y * W + i] -= raw[y * W + i - 9];
        uLongf n = compressBound(sizeof raw); Q[t] = malloc(n); compress2(Q[t], &n, raw, sizeof raw, PACK); QN[t] = n;
    }
    return a;
}
static void in_threads(void* (*f)(void*)) { next_tile = 0; pthread_t th[10]; for (int i = 0; i < 10; i++) pthread_create(&th[i], NULL, f, NULL); for (int i = 0; i < 10; i++) pthread_join(th[i], NULL); }
static uint32_t* dirt_layer(int sharp, int k) {
    const gl_tex* x = &g_gltex[g_tex[k + 1]]; const int S = sharp ? 1024 : 512; const double rep = (double)g_tile[k] * CELLS / (N - 1) / S; const float n = rep * x->w * 0.63f; int l = n > 1 ? (int)(log2f(n) + 0.5f) : 0; if (l >= x->levels) l = x->levels - 1;
    if (x->w != x->h) { printf("layer %d is %d x %d\n", k, x->w, x->h); exit(1); }
    const uint32_t w = x->w >> l ? x->w >> l : 1; D.w[sharp][k] = w; D.step[sharp][k] = rep * w; uint32_t* o = malloc(w * w * 4); memcpy(o, x->px[l], w * w * 4); for (uint32_t i = 0; i < w * w; i++) o[i] &= 0xffffff; return o;
}
static void dirt_write(const char* path) {
    const int n = N - 1; CM = malloc((size_t)n * n * sizeof *CM); in_threads(dirt_cells); D.magic = DIRT_MAGIC; D.cells = CELLS; D.side = (n + CELLS - 1) / CELLS; D.samples = N;
    for (size_t i = 0; i < (size_t)n * n; i++) for (int k = 0; k < 3; k++) { D.mul = fmaxf(D.mul, CM[i][3 + k]); D.add = fmaxf(D.add, CM[i][6 + k]); } if (D.mul > 4) D.mul = 4; if (D.add > 1) D.add = 1; if (D.add < 0.01f) D.add = 0.01f;
    CELL = malloc((size_t)n * n * 9); for (size_t i = 0; i < (size_t)n * n; i++) for (int k = 0; k < 9; k++) { /* 64 steps: between the cells it is smooth anyway */ const float v = CM[i][k] / (k < 3 ? 1 : k < 6 ? D.mul : D.add) * 63 + 0.5f; const int q = v > 63 ? 63 : v; CELL[i * 9 + k] = q << 2 | q >> 4; }
    uint32_t* pic[2][4]; for (int s = 0; s < 2; s++) for (int k = 0; k < 4; k++) pic[s][k] = dirt_layer(s, k);
#ifdef __ARM_NEON
    const char* look = getenv("DIRT_LOOK");
    if (look) {
        char f[256]; int px, pz; sscanf(look, "%255[^,],%d,%d", f, &px, &pz); static uint8_t raw[(CELLS + 2) * (CELLS + 2) * 9]; static dirt_work k; dirt_src src = {&D}; for (int s = 0; s < 2; s++) for (int i = 0; i < 4; i++) src.pic[s][i] = pic[s][i];
        for (int s = 0; s < 2; s++) {
            const int S = s ? 1024 : 512; dirt_raw(pz * D.side + px, raw); for (int y = 0; y < CELLS + 2; y++) for (int i = (CELLS + 2) * 9 - 1; i >= 9; i--) raw[y * (CELLS + 2) * 9 + i] -= raw[y * (CELLS + 2) * 9 + i - 9];
            uint8_t* to = calloc(1, DIRT_BYTES(S)); clock_t t0 = clock(); dirt_make(&src, s, px, pz, raw, &k, to, NULL); const double took = (clock() - t0) * 1000.0 / CLOCKS_PER_SEC;
            char name[300]; snprintf(name, sizeof name, "%s%d.ppm", f, S); FILE* o = fopen(name, "wb"); fprintf(o, "P6 %d %d 255\n", S * 2 + S / 2, S); uint8_t* im = calloc(1, (S * 2 + S / 2) * S * 3); double off = 0, mean[2] = {0};
            for (int l = 0, at = 0, down = 0; S >> l >= 8; at += (S >> l) * (S >> l) / 2, down += l ? S >> l : 0, l++) for (int y = 0; y < S >> l; y++) for (int x = 0; x < S >> l; x++) {
                const uint8_t* b = to + at + dirt_order(x / 4, y / 4) * 8; const int c0 = b[0] | b[1] << 8, c1 = b[2] | b[3] << 8, i = b[4 + y % 4] >> (x % 4 * 2) & 3; const int A[3] = {(c0 >> 11) * 255 / 31, (c0 >> 5 & 63) * 255 / 63, (c0 & 31) * 255 / 31}, B[3] = {(c1 >> 11) * 255 / 31, (c1 >> 5 & 63) * 255 / 63, (c1 & 31) * 255 / 31};
                uint8_t* p = im + (l ? (y + down) * (S * 5 / 2) + S * 2 + x : y * (S * 5 / 2) + x) * 3; for (int q = 0; q < 3; q++) p[q] = i == 0 ? A[q] : i == 1 ? B[q] : i == 2 ? (2 * A[q] + B[q]) / 3 : (A[q] + 2 * B[q]) / 3;
                if (!l) { float c[3]; const float u = (px + (x + 0.5f) / S) * CELLS / (N - 1), v = (pz + (y + 0.5f) / S) * CELLS / (N - 1); int lv[5]; layers(SP * CELLS / S, lv); shade(u, v, lv, 1, c); for (int q = 0; q < 3; q++) { const int e = c[q] >= 1 ? 255 : c[q] <= 0 ? 0 : c[q] * 255 + 0.5f; p[S * 3 + q] = e; off += abs(e - p[q]); mean[0] += p[q]; mean[1] += e; } }
            }
            fwrite(im, 1, (S * 5 / 2) * S * 3, o); fclose(o); printf("LOOK %d: %.1f ms, off by %.2f of 255 on average, mean %.1f, exact %.1f\n", S, took, off / S / S / 3, mean[0] / S / S / 3, mean[1] / S / S / 3);
        }
    }
#endif
    uint8_t* zp[2][4]; for (int s = 0; s < 2; s++) for (int k = 0; k < 4; k++) {
        if (s && D.w[0][k] == D.w[1][k]) { D.packed[s][k] = 0; continue; } const uint32_t n = D.w[s][k] * D.w[s][k]; uint8_t* r = malloc(n * 3); const uint8_t* p = (uint8_t*)pic[s][k]; for (uint32_t i = 0; i < n; i++) for (int c = 0; c < 3; c++) r[i * 3 + c] = p[i * 4 + c] - (i ? p[i * 4 - 4 + c] : 0); uLongf z = compressBound(n * 3); zp[s][k] = malloc(z); compress2(zp[s][k], &z, r, n * 3, 9); D.packed[s][k] = z; free(r);
    }
    Q = calloc(D.side * D.side, sizeof *Q); QN = calloc(D.side * D.side, 4); in_threads(dirt_patches); FILE* f = fopen(path, "wb"); if (!f) exit(1); fwrite(&D, sizeof D, 1, f); uint32_t at = sizeof D, art = 0;
    for (int s = 0; s < 2; s++) for (int k = 0; k < 4; k++) if (D.packed[s][k]) { fwrite(zp[s][k], 1, D.packed[s][k], f); at += D.packed[s][k]; } art = at; at += (D.side * D.side + 1) * 4;
    for (uint32_t t = 0; t <= D.side * D.side; t++) { fwrite(&at, 4, 1, f); if (t < D.side * D.side) at += QN[t]; } for (uint32_t t = 0; t < D.side * D.side; t++) fwrite(Q[t], 1, QN[t], f);
    if (ferror(f) | fclose(f)) exit(1); printf("DIRT %u x %u patches of %d cells of %.2f ft; multiplied up to %.2f, added up to %.2f; pictures %u %u %u %u and %u %u %u %u (%.1f MB); %.1f MB\n", D.side, D.side, CELLS, SP, D.mul, D.add, D.w[0][0], D.w[0][1], D.w[0][2], D.w[0][3], D.w[1][0], D.w[1][1], D.w[1][2], D.w[1][3], art / 1048576.0, at / 1048576.0); exit(0);
}
void export_ground(pack_head* h, uint32_t* tile_tex, const float* heights, int n, float spacing) {
    lot = !strcmp(h->level, "UI_Compound"); H = h; Z = heights; N = n; SP = spacing;
    LIT = malloc((size_t)n * n * 4);
    for (int r = 0; r < n; r++) for (int c = 0; c < n; c++) {
        const int l = c ? c - 1 : 0, e = c < n - 1 ? c + 1 : c, u = r ? r - 1 : 0, d = r < n - 1 ? r + 1 : r;
        ground_vertex(c, r, Z[r * n + l] - Z[r * n + e], Z[d * n + c] - Z[u * n + c], SP, 0.5f, LIT + (r * n + c) * 4);
    }
    if (getenv("DIRT")) dirt_write(getenv("DIRT"));
    const int nt = h->tiles; for (int l = 0; l < 4; l++) OUT[l] = calloc((size_t)nt * nt, sizeof(uint8_t*));
    pthread_t th[10]; for (int i = 0; i < 10; i++) pthread_create(&th[i], NULL, work, NULL); for (int i = 0; i < 10; i++) pthread_join(th[i], NULL);
    for (int t = 0; t < nt * nt; t++) { const int f = first_level(t); uint8_t* l[4]; for (int k = f; k < 4; k++) l[k - f] = OUT[k][t]; tile_tex[t] = pack_pixels(T >> f, T >> f, l, 4 - f, 0); }
    memcpy(h->fog, g_fog, 16); memcpy(h->fog0, g_fc0, 12); memcpy(h->fog1, g_fc1, 12);
}
