/* bake <out.pack> [level activity]: load a Reflex event with the game's own core, then write what it looks like for the Vita. */
#include <GLES2/gl2.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include "bake.h"
#include "rx_api.h"
#include "exposure.h"
#include "models.h"
#include "ground.h"
#include "scenery.h"
#include "settings.h"
#include "events.h"
static int CAP = 256; /* longest side of a scenery or model texture */
float g_expo = 1;
static FILE *g_ft, *g_fm, *g_fp, *g_fq; static pack_head H;
static long g_texbytes, g_meshbytes, g_tris;

/* four numbers at once, each worked out in the order the plain C had it: the same bytes come out */
typedef float v4 __attribute__((vector_size(16))); typedef int32_t i4 __attribute__((vector_size(16))); typedef uint8_t u4 __attribute__((vector_size(4)));
static inline v4 rgba4(const uint8_t* p) { u4 q; memcpy(&q, p, 4); return __builtin_convertvector(q, v4); }
static inline v4 all4(float f) { return (v4){f, f, f, f}; }
static inline v4 pick4(i4 m, v4 a, v4 b) { return (v4)((m & (i4)a) | (~m & (i4)b)); }
static inline int around(int a, int w) { return w & (w - 1) ? ((a % w) + w) % w : a & (w - 1); }
static inline v4 texel4(const gl_tex* x, int level, float u, float v, int wrap) {
    if (level >= x->levels) level = x->levels - 1;
    if (level < 0) return all4(1);
    const int w = x->w >> level > 1 ? x->w >> level : 1, h = x->h >> level > 1 ? x->h >> level : 1;
    u = u * w - 0.5f; v = v * h - 0.5f; const float fu = floorf(u), fv = floorf(v); u -= fu; v -= fv;
    int a0 = (int)fu, a1 = a0 + 1, b0 = (int)fv, b1 = b0 + 1;
    if (wrap) { a0 = around(a0, w); a1 = around(a1, w); b0 = around(b0, h); b1 = around(b1, h); }
    else { a0 = a0 < 0 ? 0 : a0 >= w ? w - 1 : a0; a1 = a1 < 0 ? 0 : a1 >= w ? w - 1 : a1; b0 = b0 < 0 ? 0 : b0 >= h ? h - 1 : b0; b1 = b1 < 0 ? 0 : b1 >= h ? h - 1 : b1; }
    const uint8_t *p = x->px[level] + (size_t)(b0 * w) * 4, *q = x->px[level] + (size_t)(b1 * w) * 4; const v4 U = all4(u), V = all4(v), Ui = all4(1 - u), Vi = all4(1 - v);
    return ((rgba4(p + a0 * 4) * Ui + rgba4(p + a1 * 4) * U) * Vi + (rgba4(q + a0 * 4) * Ui + rgba4(q + a1 * 4) * U) * V) / all4(255.0f);
}
void texel(unsigned tex, int level, float u, float v, int wrap, float out[4]) { const v4 r = texel4(&g_gltex[tex], level, u, v, wrap); memcpy(out, &r, 16); }
/* ---- the same work on many rows: RX_THREADS threads that wait between pictures ---- */
static struct { pthread_mutex_t m; pthread_cond_t go, end; void (*f)(void*, int); void* x; int rows, busy, threads; unsigned turn; _Atomic int next; } J = {PTHREAD_MUTEX_INITIALIZER, PTHREAD_COND_INITIALIZER, PTHREAD_COND_INITIALIZER};
static void rows_do(void) { for (int i; (i = J.next++) < J.rows;) J.f(J.x, i); }
static void* rows_hand(void* a) {
    for (unsigned seen = 0;;) { pthread_mutex_lock(&J.m); while (J.turn == seen) pthread_cond_wait(&J.go, &J.m); seen = J.turn; pthread_mutex_unlock(&J.m); rows_do(); pthread_mutex_lock(&J.m); if (!--J.busy) pthread_cond_signal(&J.end); pthread_mutex_unlock(&J.m); }
    return a;
}
static void rows(void (*f)(void*, int), void* x, int n, long work) { /* work: pixels in all; a small picture is not worth waking anyone */
    if (!J.threads) { const char* e = getenv("RX_THREADS"); J.threads = e ? atoi(e) : 4; if (J.threads < 1) J.threads = 1; if (J.threads > 16) J.threads = 16; for (int i = 1; i < J.threads; i++) { pthread_t t; if (pthread_create(&t, NULL, rows_hand, NULL)) { J.threads = i; break; } pthread_detach(t); } }
    if (J.threads == 1 || n < 2 || work < 16384) { for (int i = 0; i < n; i++) f(x, i); return; }
    pthread_mutex_lock(&J.m); J.f = f; J.x = x; J.rows = n; J.next = 0; J.busy = J.threads - 1; J.turn++; pthread_cond_broadcast(&J.go); pthread_mutex_unlock(&J.m); rows_do();
    pthread_mutex_lock(&J.m); while (J.busy) pthread_cond_wait(&J.end, &J.m); pthread_mutex_unlock(&J.m);
}
/* ---- block compression: the two ends of each block's own colour line ---- */
static unsigned to565(const float c[3]) {
    int q[3]; const int m[3] = {31, 63, 31};
    for (int k = 0; k < 3; k++) { q[k] = (int)(c[k] / 255 * m[k] + 0.5f); q[k] = q[k] < 0 ? 0 : q[k] > m[k] ? m[k] : q[k]; }
    return q[0] << 11 | q[1] << 5 | q[2];
}
static void block(const uint8_t px[16][4], int dxt5, uint8_t* out) {
    if (dxt5) {
        int lo = 255, hi = 0; for (int i = 0; i < 16; i++) { if (px[i][3] < lo) lo = px[i][3]; if (px[i][3] > hi) hi = px[i][3]; }
        out[0] = hi; out[1] = lo; uint64_t bits = 0;
        for (int i = 0; i < 16; i++) { int s = hi > lo ? ((hi - px[i][3]) * 7 + (hi - lo) / 2) / (hi - lo) : 0; bits |= (uint64_t)(s == 0 ? 0 : s == 7 ? 1 : s + 1) << (3 * i); }
        for (int i = 0; i < 6; i++) out[2 + i] = bits >> (8 * i);
        out += 8;
    }
    v4 P[16], mean = {0}, A3 = {0}, B3 = {0}; float cov[6], d[3] = {1, 1, 1};
    for (int i = 0; i < 16; i++) { P[i] = rgba4(px[i]); mean += P[i] / all4(16.0f); }
    for (int i = 0; i < 16; i++) { const v4 q = P[i] - mean; A3 += all4(q[0]) * q; B3 += (v4){q[1], q[1], q[2], 0} * (v4){q[1], q[2], q[2], 0}; }
    cov[0] = A3[0]; cov[1] = A3[1]; cov[2] = A3[2]; cov[3] = B3[0]; cov[4] = B3[1]; cov[5] = B3[2];
    for (int n = 0; n < 6; n++) {
        const float e[3] = {cov[0] * d[0] + cov[1] * d[1] + cov[2] * d[2], cov[1] * d[0] + cov[3] * d[1] + cov[4] * d[2], cov[2] * d[0] + cov[4] * d[1] + cov[5] * d[2]};
        const float l = sqrtf(e[0] * e[0] + e[1] * e[1] + e[2] * e[2]); if (l < 1e-3f) break; for (int k = 0; k < 3; k++) d[k] = e[k] / l;
    }
    const float dl = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]); for (int k = 0; k < 3; k++) d[k] /= dl;
    float lo = 1e9f, hi = -1e9f;
    v4 C[4][3]; /* the pixels by colour, four together */
    for (int i = 0; i < 4; i++) for (int k = 0; k < 3; k++) C[i][k] = (v4){P[i * 4][k], P[i * 4 + 1][k], P[i * 4 + 2][k], P[i * 4 + 3][k]};
    for (int i = 0; i < 4; i++) { v4 t = {0}; for (int k = 0; k < 3; k++) t += (C[i][k] - all4(mean[k])) * all4(d[k]); for (int j = 0; j < 4; j++) { if (t[j] < lo) lo = t[j]; if (t[j] > hi) hi = t[j]; } }
    const float in = (hi - lo) / 32; lo += in; hi -= in; float A[3], B[3];
    for (int k = 0; k < 3; k++) { A[k] = mean[k] + d[k] * hi; B[k] = mean[k] + d[k] * lo; }
    unsigned a = to565(A), b = to565(B); if (a < b) { const unsigned t = a; a = b; b = t; }
    uint32_t bits = 0;
    if (a != b) {
        float c[4][3];
        for (int j = 0; j < 2; j++) { const unsigned q = j ? b : a; c[j][0] = (q >> 11) * 255 / 31.0f; c[j][1] = (q >> 5 & 63) * 255 / 63.0f; c[j][2] = (q & 31) * 255 / 31.0f; }
        for (int k = 0; k < 3; k++) { c[2][k] = (2 * c[0][k] + c[1][k]) / 3; c[3][k] = (c[0][k] + 2 * c[1][k]) / 3; }
        for (int i = 0; i < 4; i++) { i4 best = {0}; v4 bd = all4(1e9f);
            for (int j = 0; j < 4; j++) { v4 e = {0}; for (int k = 0; k < 3; k++) { const v4 q = C[i][k] - all4(c[j][k]); e += q * q; } const i4 m = e < bd; bd = pick4(m, e, bd); best = (m & j) | (~m & best); }
            bits |= (uint32_t)(best[0] | best[1] << 2 | best[2] << 4 | best[3] << 6) << (8 * i); }
    }
    out[0] = a; out[1] = a >> 8; out[2] = b; out[3] = b >> 8; memcpy(out + 4, &bits, 4);
}
static unsigned order(unsigned x, unsigned y, unsigned w, unsigned h) { /* the chip's: bits interleaved, y lowest, over the shorter side */
    unsigned out = 0, s = 0; while ((2u << s) <= (w < h ? w : h)) s++;
    for (unsigned b = 0; b < s; b++) out |= (y >> b & 1) << (2 * b) | (x >> b & 1) << (2 * b + 1);
    return out | ((w > h ? x : y) >> s) << (2 * s);
}
unsigned (*g_pixels_known)(const uint8_t* d, unsigned n); /* bodies.c: the same picture once */
typedef struct { const uint8_t* from; uint8_t* to; int lw, bw, bh, bs, alpha; } squares;
static void square_row(void* a, int y) { const squares* q = a; for (int x = 0; x < q->bw; x++) { uint8_t px[16][4]; for (int j = 0; j < 4; j++) memcpy(px[j * 4], q->from + ((y * 4 + j) * q->lw + x * 4) * 4, 16); block(px, q->alpha, q->to + order(x, y, q->bw, q->bh) * q->bs); } }
unsigned pack_pixels(int w, int h, uint8_t* const* rgba, int levels, int alpha) {
    if (getenv("BAKE_DUMP")) { static int n; char f[256]; snprintf(f, sizeof f, "%s/%03d.ppm", getenv("BAKE_DUMP"), n++); FILE* o = fopen(f, "wb"); if (o) { fprintf(o, "P6 %d %d 255\n", w, h); for (int i = 0; i < w * h; i++) { const int a8 = rgba[0][i * 4 + 3]; for (int k = 0; k < 3; k++) fputc(rgba[0][i * 4 + k] * a8 / 255 + (k == 2 ? (255 - a8) / 2 : 0), o); } fclose(o); } } /* looking at what is packed: see-through is dark blue */
    static uint8_t buf[4 << 20]; uint32_t n = 0; const int bs = alpha ? 16 : 8;
    for (int l = 0; l < levels; l++) {
        const int lw = w >> l, lh = h >> l, bw = lw / 4, bh = lh / 4;
        squares q = {rgba[l], buf + n, lw, bw, bh, bs, alpha}; rows(square_row, &q, bh, (long)lw * lh);
        n += bw * bh * bs;
    }
    if (g_pixels_known) { const unsigned k = g_pixels_known(buf, n); if (k != ~0u) return k; }
    const pack_tex t = {w, h, levels, alpha, n}; fwrite(&t, sizeof t, 1, g_ft); fwrite(buf, 1, n, g_ft);
    g_texbytes += n; return H.ntex++;
}
typedef struct { const gl_tex* x; const float* tint; float gain; uint8_t* to; int first, w, h, k, m, square; _Atomic int alpha; } picture;
static void picture_row(void* a, int y) {
    picture* p = a; const int k = p->k, m = p->m, w = p->w, h = p->h; const v4 tint = {p->tint[0], p->tint[1], p->tint[2], 0}, some = all4(p->tint[3]), gain = all4(p->gain), one = all4(1), none = {0}, part = all4((float)(k * m)); int alpha = 0; uint8_t* o = p->to + (size_t)y * w * 4;
    for (int c = 0; c < w; c++, o += 4) {
        v4 t = {0}; /* a picture without its own smaller levels is averaged down */
        for (int j = 0; j < m; j++) for (int i = 0; i < k; i++) t += texel4(p->x, p->first, (c + (i + 0.5f) / k) / w, (y + (j + 0.5f) / m) / h, 1) / part;
        v4 q = t + (tint * all4(t[0]) - t) * some; if (p->square) q = q * q * all4(2); q *= gain;
        const i4 big = q >= one, low = q <= none; const i4 b = __builtin_convertvector(pick4(big | low, none, q) * all4(255) + all4(0.5f), i4);
        for (int e = 0; e < 3; e++) o[e] = big[e] ? 255 : low[e] ? 0 : b[e];
        o[3] = t[3] * 255 + 0.5f; alpha |= o[3] < 250;
    }
    if (alpha) p->alpha = 1;
}
unsigned pack_texture(unsigned gl, const float* tint, float gain, int square) {
    static struct { unsigned gl; float t[4], gain; int sq; unsigned id; } seen[65536]; static int n;
    const float none[4] = {0}; if (!tint) tint = none;
    for (int i = 0; i < n; i++) if (seen[i].gl == gl && !memcmp(seen[i].t, tint, 16) && seen[i].gain == gain && seen[i].sq == square) return seen[i].id;
    const gl_tex* x = &g_gltex[gl]; int w = 4, h = 4, first = 0;
    while (first + 1 < x->levels && ((x->w >> first) > CAP || (x->h >> first) > CAP)) first++;
    const int sw = x->w >> first, sh = x->h >> first;
    while (w < sw && w < CAP) w *= 2; while (h < sh && h < CAP) h *= 2;
    uint8_t* lv[12]; int levels = 0, alpha = 0; lv[0] = malloc((size_t)w * h * 4);
    picture pic = {x, tint, gain, lv[0], first, w, h, sw > w ? sw / w : 1, sh > h ? sh / h : 1, square}; rows(picture_row, &pic, h, (long)w * h); alpha = pic.alpha;
    for (levels = 1; (w >> levels) >= 8 && (h >> levels) >= 8; levels++) {
        const int lw = w >> levels, lh = h >> levels, pw = lw * 2; lv[levels] = malloc((size_t)lw * lh * 4);
        for (int y = 0; y < lh; y++) for (int c = 0; c < lw; c++) for (int e = 0; e < 4; e++) { const uint8_t* p = lv[levels - 1] + (y * 2 * pw + c * 2) * 4 + e; lv[levels][(y * lw + c) * 4 + e] = (p[0] + p[4] + p[pw * 4] + p[pw * 4 + 4] + 2) / 4; }
    }
    seen[n].gl = gl; memcpy(seen[n].t, tint, 16); seen[n].gain = gain; seen[n].sq = square;
    const unsigned id = seen[n++].id = pack_pixels(w, h, lv, levels, alpha);
    for (int i = 0; i < levels; i++) free(lv[i]);
    return id;
}
void pack_mesh_add(const pack_mesh* m, const pack_vert* v, const uint16_t* i) { fwrite(m, sizeof *m, 1, g_fm); fwrite(v, sizeof *v, m->nv, g_fm); fwrite(i, 2, m->ni, g_fm); if (m->ni & 1) fwrite("\0", 1, 2, g_fm); H.nmesh++; g_meshbytes += m->nv * sizeof *v + m->ni * 2; g_tris += m->ni / 3; }
#ifdef BODIES
static void piece_in(const pack_piece* m, const pack_skin* v, const uint16_t* i);
void pack_piece_add(const pack_piece* m, const pack_skin* v, const uint16_t* i) { piece_in(m, v, i); }
#else
void pack_piece_add(const pack_piece* m, const pack_skin* v, const uint16_t* i) { fwrite(m, sizeof *m, 1, g_fq); fwrite(v, sizeof *v, m->nv, g_fq); fwrite(i, 2, m->ni, g_fq); if (m->ni & 1) fwrite("\0", 1, 2, g_fq); H.npiece++; printf("  piece: rider %d, %u vertices, %u triangles, %u bones\n", m->rider, m->nv, m->ni / 3, m->nbones); }
#endif
void pack_prop_add(const pack_prop* p) { fwrite(p, sizeof *p, 1, g_fp); H.nprop++; }
static void pour(FILE* from, FILE* to) { static char b[1 << 20]; size_t n; rewind(from); while ((n = fread(b, 1, sizeof b, from))) fwrite(b, 1, n, to); fclose(from); }

#ifndef BODIES
unsigned bodies_count(void) { return 0; }
int main(int argc, char** argv) {
    setenv("RX_JOB_THREADS", "0", 1); if (argc > 4 && !strcmp(argv[4], "dirt")) setenv("DIRT", argv[1], 1); /* bake <out.dirt> <level> <activity> dirt: only that (x_ground.c) */
    settings_load("/nonexistent"); g_settings.sky = 1; g_settings.people = 0; g_settings.water = 0; g_settings.forest = 0; g_settings.screens = 0; g_settings.extras = 1;
    struct rx_session* s = rx_session_create(DATA_DIR "/game"); rx_event_spec ev; rx_session_event_default(&ev); ev.riders = 1;
    if (argc > 3) { snprintf(ev.location, sizeof ev.location, "%s", argv[2]); snprintf(ev.event_type, sizeof ev.event_type, "%s", argv[3]); }
    if (!s || rx_session_event_load(s, &ev)) { printf("event: %s\n", rx_session_last_error(s)); return 1; }
    for (int i = 0; i < 4000 && rx_session_get_state(s) != RX_SESSION_RACING; i++) if (rx_session_advance(s)) return printf("%s\n", rx_session_last_error(s)), 1;
    rx_appearance look; rx_terrain_info ti;
    if (rx_session_appearance(s, 0, &look) || rx_session_terrain(s, &ti)) return printf("no appearance or terrain\n"), 1;
    const int n = ti.samples; float* z = malloc((size_t)n * n * 4); rx_session_terrain_heights(s, z, 0, 0, n, n);
    printf("%s / %s: ground %d samples %.2f ft apart\n", ev.location, ev.event_type, n, ti.spacing);
    exposure_set(ev.location); g_expo = export_exposure();
    if (!models_open(DATA_DIR "/game")) return 1;
    if (!ground_load(ev.location) || !scenery_load(ev.location, ev.event_type)) return 1;
    g_ft = tmpfile(); g_fm = tmpfile(); g_fp = tmpfile(); g_fq = tmpfile();
    H.magic = PACK_MAGIC; H.tiles = 16; H.min_x = ti.min_x; H.max_z = ti.max_z; H.world = (n - 1) * ti.spacing; H.gain = g_expo;
    const float lamp[4] = {0.2925f, 0.52f, 0.2275f, 0.45f}; memcpy(H.lamp, lamp, 16);
    snprintf(H.level, sizeof H.level, "%s", ev.location); snprintf(H.activity, sizeof H.activity, "%s", ev.event_type);
    static uint32_t tiles[256]; export_ground(&H, tiles, z, n, ti.spacing); const long ground = g_texbytes;
    export_scenery(); /* the bike and rider are in bodies.pack */
    FILE* f = fopen(argv[1], "wb"); fwrite(&H, sizeof H, 1, f); pour(g_ft, f); fwrite(tiles, 4, H.tiles * H.tiles, f); pour(g_fm, f); pour(g_fp, f); pour(g_fq, f); if (!strcmp(H.level, "UI_Compound")) { static float b[4][4][3]; int export_boards(float (*)[4][3]); const uint32_t n = export_boards(b); fwrite(&n, 4, 1, f); fwrite(b, sizeof b, 1, f); printf("%u boards\n", n); } fclose(f);
    printf("%u textures (%.1f MB, ground %.1f), %u meshes (%.1f MB, %ld k triangles), %u props, %u pieces, exposure %.2f\n", H.ntex, g_texbytes / 1048576.0, ground / 1048576.0, H.nmesh, g_meshbytes / 1048576.0, g_tris / 1000, H.nprop, H.npiece, g_expo);
    return 0;
}
#endif
