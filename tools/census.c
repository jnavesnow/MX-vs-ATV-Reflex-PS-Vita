/* census <level> <activity> [career]: what stands in a level as the core has it: the markers, the forest's trees (with trunks), the physics props; for comparing collision with the picture */
#include "rx_api.h"
#include "rx_activation_api.h"
#include "rx_heap.h"
#include "rx_vita_mem.h"
#include "rx_game.h"
#include "phys_coll_shape.h"
#include "build_alloc.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../app/pack.h"
#include "build_world.h"
/* what is drawn (the pack): its surface as points in cells of CELL feet */
#define CELL 2.0f
static uint64_t* g_set; static uint32_t g_mask = (1u << 24) - 1; static uint64_t key(const float* p, int i, int j, int k) { return (uint64_t)((int)floorf(p[0] / CELL) + i + 100000) << 42 | (uint64_t)((int)floorf(p[1] / CELL) + j + 100000) << 21 | (uint64_t)((int)floorf(p[2] / CELL) + k + 100000); }
static uint32_t slot(uint64_t k) { return (uint32_t)((k * 11400714819323198485ull) >> 40) & g_mask; }
static int has(uint64_t k) { for (uint32_t s = slot(k);; s = (s + 1) & g_mask) { if (g_set[s] == k) return 1; if (!g_set[s]) return 0; } }
static uint32_t g_nset; static void put(uint64_t k) { uint32_t s = slot(k); while (g_set[s]) { if (g_set[s] == k) return; s = (s + 1) & g_mask; } if (++g_nset > g_mask - g_mask / 8) { puts("full"); exit(1); } g_set[s] = k; }
static int seen(const float* p, int r) { for (int i = -r; i <= r; i++) for (int j = -r; j <= r; j++) for (int k = -r; k <= r; k++) if (has(key(p, i, j, k))) return 1; return 0; }
static void surface(const float* a, const float* b, const float* c, void (*f)(const float*)) {
    float e[2] = {0, 0}; for (int k = 0; k < 3; k++) e[0] += (b[k] - a[k]) * (b[k] - a[k]), e[1] += (c[k] - a[k]) * (c[k] - a[k]); float l3 = 0; for (int k = 0; k < 3; k++) l3 += (b[k] - c[k]) * (b[k] - c[k]); const int n = (int)(sqrtf(fmaxf(l3, fmaxf(e[0], e[1]))) / CELL) + 1; if (n > 3000) return;
    for (int i = 0; i <= n; i++) for (int j = 0; j <= n - i; j++) { float p[3]; for (int k = 0; k < 3; k++) p[k] = a[k] + (b[k] - a[k]) * i / n + (c[k] - a[k]) * j / n; f(p); }
}
static uint8_t g_wanted[1024][1024]; /* 16 ft squares with something solid */ static uint8_t* wanted(float x, float z) { const int i = (int)floorf(x / 16) + 512, j = (int)floorf(z / 16) + 512; static uint8_t none; none = 0; return i < 0 || j < 0 || i > 1023 || j > 1023 ? &none : &g_wanted[i][j]; }
static void drawn(const float* p) { if (*wanted(p[0], p[2])) put(key(p, 0, 0, 0)); }
static struct rx_session* S; static rx_terrain_info TI; static float* g_z;
static float ground(const float* p) { const float x = (p[0] - TI.min_x) / TI.spacing, z = (TI.max_z - p[2]) / TI.spacing; const int c = (int)x, r = (int)z; return c < 0 || r < 0 || c >= TI.samples || r >= TI.samples ? -1e9f : g_z[r * TI.samples + c]; }
static int pack_in(const char* path) {
    FILE* f = fopen(path, "rb"); if (!f) return 0; pack_head h; fread(&h, sizeof h, 1, f); for (uint32_t i = 0; i < h.ntex; i++) { pack_tex t; fread(&t, sizeof t, 1, f); fseek(f, t.bytes, SEEK_CUR); } fseek(f, h.tiles * h.tiles * 4, SEEK_CUR);
    pack_mesh* m = calloc(h.nmesh, sizeof *m); pack_vert** v = calloc(h.nmesh, 8); uint16_t** ix = calloc(h.nmesh, 8); for (uint32_t i = 0; i < h.nmesh; i++) { fread(&m[i], sizeof *m, 1, f); v[i] = malloc(m[i].nv * sizeof **v); ix[i] = malloc(m[i].ni * 2 + 2); fread(v[i], sizeof **v, m[i].nv, f); fread(ix[i], 2, m[i].ni + (m[i].ni & 1), f); }
    pack_prop* p = calloc(h.nprop + 1, sizeof *p); fread(p, sizeof *p, h.nprop, f); fclose(f);
    for (uint32_t i = 0; i < h.nmesh; i++) { if (m[i].kind == MESH_SKY || m[i].from > 0) continue; for (uint32_t q = 0; q < (m[i].set < 0 ? 1 : h.nprop); q++) { if (m[i].set >= 0 && p[q].set != m[i].set) continue; for (uint32_t t = 0; t + 2 < m[i].ni; t += 3) { float w[3][3]; for (int k = 0; k < 3; k++) { const float* a = v[i][ix[i][t + k]].p; if (m[i].set < 0) memcpy(w[k], a, 12); else for (int e = 0; e < 3; e++) w[k][e] = a[0] * p[q].m[e] + a[1] * p[q].m[4 + e] + a[2] * p[q].m[8 + e] + p[q].m[12 + e]; } int any = 0; const float x0 = fminf(w[0][0], fminf(w[1][0], w[2][0])), x1 = fmaxf(w[0][0], fmaxf(w[1][0], w[2][0])), z0 = fminf(w[0][2], fminf(w[1][2], w[2][2])), z1 = fmaxf(w[0][2], fmaxf(w[1][2], w[2][2])); for (float x = x0; !any && x < x1 + 16; x += 16) for (float z = z0; !any && z < z1 + 16; z += 16) any = *wanted(fminf(x, x1), fminf(z, z1)); if (any) surface(w[0], w[1], w[2], drawn); } } } return 1;
}
static int g_n, g_bad, g_way[2]; static float g_lo[3], g_hi[3]; static int g_first; static void solid(const float* p) { const float g = ground(p); if (g_first) { if (p[1] >= g + 1.5f && p[1] <= g + 60) for (int i = -1; i < 2; i++) for (int j = -1; j < 2; j++) *wanted(p[0] + 4 * i, p[2] + 4 * j) = 1; return; } if (p[1] < g + 1.5f || p[1] > g + 60) return; g_n++; if (seen(p, 1)) return; g_bad++; for (int k = 0; k < 3; k++) g_lo[k] = fminf(g_lo[k], p[k]), g_hi[k] = fmaxf(g_hi[k], p[k]); }
static void turn(const float* q, const float* o, const float* a, float* w) { float t[3] = {2 * (q[1] * a[2] - q[2] * a[1]), 2 * (q[2] * a[0] - q[0] * a[2]), 2 * (q[0] * a[1] - q[1] * a[0])}; w[0] = o[0] + a[0] + q[3] * t[0] + q[1] * t[2] - q[2] * t[1]; w[1] = o[1] + a[1] + q[3] * t[1] + q[2] * t[0] - q[0] * t[2]; w[2] = o[2] + a[2] + q[3] * t[2] + q[0] * t[1] - q[1] * t[0]; }
static void box_faces(const float* q, const float* o, const float* e) { static const uint8_t f[12][3] = {{0,1,3},{0,3,2},{4,5,7},{4,7,6},{0,1,5},{0,5,4},{2,3,7},{2,7,6},{0,2,6},{0,6,4},{1,3,7},{1,7,5}}; float w[8][3]; for (int k = 0; k < 8; k++) { const float a[3] = {k & 1 ? e[0] : -e[0], k & 2 ? e[1] : -e[1], k & 4 ? e[2] : -e[2]}; turn(q, o, a, w[k]); } for (int k = 0; k < 12; k++) surface(w[f[k][0]], w[f[k][1]], w[f[k][2]], solid); }
static void shape_in(rx_addr s, const float* q, const float* o, int depth) {
    const uint32_t vt = U32(s, 0); if (vt == 0x00976608) { for (int i = 0; i < I32(s, 0x20); i++) { float w[3][3]; for (int k = 0; k < 3; k++) { const rx_addr a = U32(s, 0x24) + 0x30u * i + 0x10u * k; const float p[3] = {F32(a, 0), F32(a, 4), F32(a, 8)}; turn(q, o, p, w[k]); } surface(w[0], w[1], w[2], solid); } }
    else if (vt == 0x009766bc) { const float e[3] = {F32(s, 0x20), F32(s, 0x24), F32(s, 0x28)}; box_faces(q, o, e); }
    else if (vt == 0x00976728) { const float r = F32(s, 0x20) * 0.7f, e[3] = {r, F32(s, 0x24) / 2, r}; box_faces(q, o, e); }
    else if (vt == 0x00976674) { const float r = F32(s, 0x20) * 0.6f, e[3] = {r, r, r}; box_faces(q, o, e); }
    else if ((vt == 0x00976774 || vt == 0x009767a0) && depth < 3) { const rx_addr c = U32(s, 0x2c), n = (U32(s, 0x30) - c) / 4; for (uint32_t i = 0; i < n; i++) { rx_addr h = U32(c, 4 * i); const rx_addr F = rx_reflex_aligned_alloc(0x40); for (int k = 0; k < 4; k++) SF32(F, 4 * k, q[k]), SF32(F, 16 + 4 * k, k < 3 ? o[k] : 0); phys_composite_child_rotation(s, i, F, F + 32); phys_composite_child_position(s, i, F, F + 16, F + 48); float cq[4], co[3]; for (int k = 0; k < 4; k++) cq[k] = F32(F, 32 + 4 * k); for (int k = 0; k < 3; k++) co[k] = F32(F, 48 + 4 * k); if (h) shape_in(h, cq, co, depth + 1); } }
    else printf("  shape %x not looked at\n", vt);
}
static void collision(const char* path) {
    g_set = calloc(g_mask + 1, 8); rx_session_terrain(S, &TI); g_z = malloc((size_t)TI.samples * TI.samples * 4); rx_session_terrain_heights(S, g_z, 0, 0, TI.samples, TI.samples);
    const rx_addr w0 = U32(0, RX_PHYS_WORLDS + 0xc), w1 = U32(0, RX_PHYS_WORLDS + 0x10); printf("%u physics worlds\n", (w1 - w0) / 4); long all = 0, bad = 0; for (g_first = 1; g_first >= 0; g_first--) { if (!g_first && !pack_in(path)) { printf("no pack %s\n", path); return; }
    for (rx_addr a = w1 - 4; a < w1; a += 4) { const rx_addr W = U32(a, 0); const rx_addr r0 = U32(W, 0x19c0), r1 = U32(W, 0x19c4); if (!g_first) printf("world %x: %u solids\n", W, (r1 - r0) >> 6);
        for (rx_addr r = r0; r < r1; r += 0x40) { const rx_addr s = U32(r, 0x28); if (!s) continue; const float o[3] = {F32(r, 0), F32(r, 4), F32(r, 8)}, q[4] = {F32(r, 16), F32(r, 20), F32(r, 24), F32(r, 28)}; const float q2[4] = {-q[0], -q[1], -q[2], q[3]}; if (g_first) { shape_in(s, q, o, 0); shape_in(s, q2, o, 0); continue; } int bn = 0, bb = 0, way = 0; float lo[3], hi[3]; for (int t = 0; t < 2; t++) { g_n = g_bad = 0; for (int k = 0; k < 3; k++) g_lo[k] = 1e9f, g_hi[k] = -1e9f; shape_in(s, t ? q2 : q, o, 0); if (!t || g_bad < bb) { bn = g_n; bb = g_bad; way = t; memcpy(lo, g_lo, 12); memcpy(hi, g_hi, 12); } } g_n = bn; g_bad = bb; memcpy(g_lo, lo, 12); memcpy(g_hi, hi, 12); g_way[way]++; all += g_n; if (!U8(r, 0x38)) { printf("  off: at %.0f %.0f %.0f\n", o[0], o[1], o[2]); continue; } bad += g_bad;
            if (g_bad > 20 || g_bad * 2 > g_n) { const rx_addr e = U32(r, 0x30); char name[64] = ""; const rx_addr nm = e ? U32(e, 0x18) : 0; for (int k = 0; nm > 0x10000 && k < 63 && (name[k] = U8(nm, k)); k++) ; printf("  UNSEEN %d of %d: shape %x at %.0f %.0f %.0f, spans %.0f %.0f %.0f .. %.0f %.0f %.0f; owner %x vt %x '%s' mat %x\n", g_bad, g_n, U32(s, 0), o[0], o[1], o[2], g_lo[0], g_lo[1], g_lo[2], g_hi[0], g_hi[1], g_hi[2], e, e ? U32(e, 0) : 0, name, U32(r, 0x20)); } } }
    }
    printf("solid surface points %ld, unseen %ld; ways %d %d\n", all, bad, g_way[0], g_way[1]);
}
int main(int c, char** v) {
    setenv("RX_JOB_THREADS", "0", 1); struct rx_session* s = rx_session_create(DATA_DIR "/game"); rx_event_spec e; rx_session_event_default(&e); e.riders = 1; e.ai_difficulty = 0; e.vehicle_class = -1;
    snprintf(e.location, sizeof e.location, "%s", v[1]); snprintf(e.event_type, sizeof e.event_type, "%s", v[2]); const int career = c > 3; if (!strcmp(v[2], "FreeRide")) { rx_session_event_in_career_mode(s, career); }
    if (rx_session_event_load(s, &e)) return printf("%s %s FAIL %s\n", v[1], v[2], rx_session_last_error(s)), 1;
    for (int i = 0; i < 900; i++) if (rx_session_advance_dt(s, 1 / 60.0f)) return printf("FAIL step\n"), 1;
    printf("== %s %s career %d state %d\n", v[1], v[2], career, rx_session_get_state(s));
    static rx_ambient_entity z[2000]; rx_ambient_info q; const int na = rx_session_ambient_entities(s, z, 2000, NULL, 0, &q);
    static rx_scene_object o[8000]; const int n = rx_session_scene_objects(s, o, 8000); printf("ambient %d, scene objects %d\n", na, n);
    for (int i = 0; i < n; i++) if (!strncmp(o[i].name, "AAA_", 4) || !strncmp(o[i].name, "DISC_", 5) || getenv("ALL")) { int at = -1; for (int k = 0; k < na; k++) if (z[k].entity_id == o[i].entity_id) at = k; printf("  obj %d vt %x '%s' model '%s' at %.0f %.0f %.0f; ambient #%d kind %d flags %d\n", o[i].entity_id, o[i].vtable, o[i].name, o[i].model, o[i].matrix[12], o[i].matrix[13], o[i].matrix[14], at, at < 0 ? -1 : z[at].kind, at < 0 ? -1 : z[at].flags); }
    static rx_prop p[4000]; const int np = rx_session_props(s, p, 4000); int hid = 0, hidc = 0; for (int i = 0; i < np && i < 4000; i++) { if (!(p[i].flags & 1)) { hid++; if ((p[i].flags & 24) == 24) { hidc++; printf("  prop %d kind %d hidden but solid at %.0f %.0f %.0f\n", p[i].entity_id, p[i].kind, p[i].matrix[12], p[i].matrix[13], p[i].matrix[14]); } } } printf("props %d, hidden %d, hidden and solid %d\n", np, hid, hidc);
    S = s; if (getenv("PACK")) collision(getenv("PACK"));
    rx_addr w = 0; for (int i = 0; i < rx_heap_blocks() && !w; i++) { rx_addr a; uint32_t m; int l; rx_heap_block(i, &a, &m, &l); if (l && m >= 0x31f0 && U32(a, 0) == 0x0095b594) w = a; for (uint32_t k = 0; l && !w && m >= 0x31f0 && k < 64; k += 4) if (U32(a, k) == 0x0095b594) w = a + k; }
    if (!w) { printf("no forest\n"); return 0; }
    const rx_addr info = U32(w, 0x31ec), A = U32(U32(w, 0x9c), 0x44); const uint32_t types = U32(A, 0x24ad0); int solid[24] = {0}, count[24] = {0};
    for (uint32_t t = 0; t < types; t++) solid[t] = U8(info, 0x160 + 2 * t) | U8(info, 0x161 + 2 * t) << 1; const uint32_t total = U32(A, 0x24aec); const rx_addr T = U32(A, 0x24ae8);
    FILE* f = NULL; if (getenv("TREES")) f = fopen(getenv("TREES"), "w");
    for (uint32_t i = 0; i < total; i++) { const int t = (int)F32(T, i * 0x30 + 12); if (t >= 0 && t < 24) count[t]++; if (f) fprintf(f, "%.2f %.2f %.2f %d %.3f %.3f\n", F32(T, i * 0x30), F32(T, i * 0x30 + 4), F32(T, i * 0x30 + 8), t, F32(T, i * 0x30 + 16), F32(T, i * 0x30 + 20)); } if (f) fclose(f);
    printf("forest: %u trees of %u types:", total, types); int st = 0; for (uint32_t t = 0; t < types; t++) printf(" %d%s", count[t], solid[t] ? "(solid)" : ""), st += solid[t] ? count[t] : 0; printf("; %d solid\n", st); return 0;
}
