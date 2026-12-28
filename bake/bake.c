/* bake <out.pack> [level activity]: load a Reflex event with the game's own core, then write what it looks like for the Vita. */
#include <GLES2/gl2.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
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

void texel(unsigned tex, int level, float u, float v, int wrap, float out[4]) {
    const gl_tex* x = &g_gltex[tex]; if (level >= x->levels) level = x->levels - 1;
    out[0] = out[1] = out[2] = out[3] = 1; if (level < 0) return;
    const int w = x->w >> level > 1 ? x->w >> level : 1, h = x->h >> level > 1 ? x->h >> level : 1;
    u = u * w - 0.5f; v = v * h - 0.5f; const float fu = floorf(u), fv = floorf(v); u -= fu; v -= fv;
    int a[2] = {(int)fu, (int)fu + 1}, b[2] = {(int)fv, (int)fv + 1};
    for (int i = 0; i < 2; i++) if (wrap) { a[i] = ((a[i] % w) + w) % w; b[i] = ((b[i] % h) + h) % h; }
        else { a[i] = a[i] < 0 ? 0 : a[i] >= w ? w - 1 : a[i]; b[i] = b[i] < 0 ? 0 : b[i] >= h ? h - 1 : b[i]; }
    for (int k = 0; k < 4; k++) {
        #define P(i, j) x->px[level][(b[j] * w + a[i]) * 4 + k]
        out[k] = ((P(0, 0) * (1 - u) + P(1, 0) * u) * (1 - v) + (P(0, 1) * (1 - u) + P(1, 1) * u) * v) / 255.0f;
    }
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
    float mean[3] = {0}, cov[6] = {0}, d[3] = {1, 1, 1};
    for (int i = 0; i < 16; i++) for (int k = 0; k < 3; k++) mean[k] += px[i][k] / 16.0f;
    for (int i = 0; i < 16; i++) { const float r = px[i][0] - mean[0], g = px[i][1] - mean[1], b = px[i][2] - mean[2]; cov[0] += r * r; cov[1] += r * g; cov[2] += r * b; cov[3] += g * g; cov[4] += g * b; cov[5] += b * b; }
    for (int n = 0; n < 6; n++) {
        const float e[3] = {cov[0] * d[0] + cov[1] * d[1] + cov[2] * d[2], cov[1] * d[0] + cov[3] * d[1] + cov[4] * d[2], cov[2] * d[0] + cov[4] * d[1] + cov[5] * d[2]};
        const float l = sqrtf(e[0] * e[0] + e[1] * e[1] + e[2] * e[2]); if (l < 1e-3f) break; for (int k = 0; k < 3; k++) d[k] = e[k] / l;
    }
    const float dl = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]); for (int k = 0; k < 3; k++) d[k] /= dl;
    float lo = 1e9f, hi = -1e9f;
    for (int i = 0; i < 16; i++) { float t = 0; for (int k = 0; k < 3; k++) t += (px[i][k] - mean[k]) * d[k]; if (t < lo) lo = t; if (t > hi) hi = t; }
    const float in = (hi - lo) / 32; lo += in; hi -= in; float A[3], B[3];
    for (int k = 0; k < 3; k++) { A[k] = mean[k] + d[k] * hi; B[k] = mean[k] + d[k] * lo; }
    unsigned a = to565(A), b = to565(B); if (a < b) { const unsigned t = a; a = b; b = t; }
    uint32_t bits = 0;
    if (a != b) {
        float c[4][3];
        for (int j = 0; j < 2; j++) { const unsigned q = j ? b : a; c[j][0] = (q >> 11) * 255 / 31.0f; c[j][1] = (q >> 5 & 63) * 255 / 63.0f; c[j][2] = (q & 31) * 255 / 31.0f; }
        for (int k = 0; k < 3; k++) { c[2][k] = (2 * c[0][k] + c[1][k]) / 3; c[3][k] = (c[0][k] + 2 * c[1][k]) / 3; }
        for (int i = 0; i < 16; i++) { int best = 0; float bd = 1e9f;
            for (int j = 0; j < 4; j++) { float e = 0; for (int k = 0; k < 3; k++) e += (px[i][k] - c[j][k]) * (px[i][k] - c[j][k]); if (e < bd) { bd = e; best = j; } }
            bits |= (uint32_t)best << (2 * i); }
    }
    out[0] = a; out[1] = a >> 8; out[2] = b; out[3] = b >> 8; memcpy(out + 4, &bits, 4);
}
static unsigned order(unsigned x, unsigned y, unsigned w, unsigned h) { /* the chip's: bits interleaved, y lowest, over the shorter side */
    unsigned out = 0, s = 0; while ((2u << s) <= (w < h ? w : h)) s++;
    for (unsigned b = 0; b < s; b++) out |= (y >> b & 1) << (2 * b) | (x >> b & 1) << (2 * b + 1);
    return out | ((w > h ? x : y) >> s) << (2 * s);
}
unsigned (*g_pixels_known)(const uint8_t* d, unsigned n); /* bodies.c: the same picture once */
unsigned pack_pixels(int w, int h, uint8_t* const* rgba, int levels, int alpha) {
    if (getenv("BAKE_DUMP")) { static int n; char f[256]; snprintf(f, sizeof f, "%s/%03d.ppm", getenv("BAKE_DUMP"), n++); FILE* o = fopen(f, "wb"); if (o) { fprintf(o, "P6 %d %d 255\n", w, h); for (int i = 0; i < w * h; i++) { const int a8 = rgba[0][i * 4 + 3]; for (int k = 0; k < 3; k++) fputc(rgba[0][i * 4 + k] * a8 / 255 + (k == 2 ? (255 - a8) / 2 : 0), o); } fclose(o); } } /* looking at what is packed: see-through is dark blue */
    static uint8_t buf[4 << 20]; uint32_t n = 0; const int bs = alpha ? 16 : 8;
    for (int l = 0; l < levels; l++) {
        const int lw = w >> l, lh = h >> l, bw = lw / 4, bh = lh / 4;
        for (int y = 0; y < bh; y++) for (int x = 0; x < bw; x++) {
            uint8_t px[16][4]; for (int j = 0; j < 4; j++) memcpy(px[j * 4], rgba[l] + ((y * 4 + j) * lw + x * 4) * 4, 16);
            block(px, alpha, buf + n + order(x, y, bw, bh) * bs);
        }
        n += bw * bh * bs;
    }
    if (g_pixels_known) { const unsigned k = g_pixels_known(buf, n); if (k != ~0u) return k; }
    const pack_tex t = {w, h, levels, alpha, n}; fwrite(&t, sizeof t, 1, g_ft); fwrite(buf, 1, n, g_ft);
    g_texbytes += n; return H.ntex++;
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
    for (int y = 0; y < h; y++) for (int c = 0; c < w; c++) {
        float t[4] = {0}; uint8_t* o = lv[0] + (y * w + c) * 4; /* a picture without its own smaller levels is averaged down */
        const int k = sw > w ? sw / w : 1, m = sh > h ? sh / h : 1;
        for (int j = 0; j < m; j++) for (int i = 0; i < k; i++) { float q[4]; texel(gl, first, (c + (i + 0.5f) / k) / w, (y + (j + 0.5f) / m) / h, 1, q); for (int e = 0; e < 4; e++) t[e] += q[e] / (k * m); }
        const float r = t[0];
        for (int e = 0; e < 3; e++) { float q = t[e] + (tint[e] * r - t[e]) * tint[3]; if (square) q = q * q * 2; q *= gain; o[e] = q >= 1 ? 255 : q <= 0 ? 0 : q * 255 + 0.5f; }
        o[3] = t[3] * 255 + 0.5f; alpha |= o[3] < 250;
    }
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
