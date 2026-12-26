/* the vehicle and rider standing in the menus (the SHIELD viewer's models_preview), and what to load for them */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "events.h"
#include "models.h"
#include "store.h"
#include "../app/shared.h"
void models_choice(int model, const int* parts, int np, const int* gear, int ng, body_choice* out) {
    memset(out, 0, sizeof *out); if (model >= 0 && np) gfx_parts(out->vehicle = body_vehicle(model, parts, np), model, parts, np);
    static const int order[] = {3, 1, 2, 4, 9, 11}; int type[32], skin = -1; gar_item it; if (ng > 32) ng = 32;
    for (int i = 0; i < ng; i++) { type[i] = events_gear(gear[i], &it) ? it.type : -1; if (type[i] == 10) skin = gear[i]; }
    for (int o = 0; o < 6; o++) for (int i = 0; i < ng; i++) if (type[i] == order[o] && out->ngear < 12) { const uint32_t k = body_gear(gear[i], skin); if (o == 1) out->helmet = k; if (o == 2) out->goggles = k; out->gear[out->ngear++] = k; }
}
void models_build(int model, const int* parts, int np, const int* gear, int ng, int* bike, int* rider) {
    body_choice c; models_choice(model, parts, np, gear, ng, &c); gfx_show(&c); *bike = gfx_facts()->bikes > 0; *rider = gfx_facts()->riders > 0;
}
static void mul(const float* a, const float* b, float* o) { float r[16]; for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) r[i * 4 + j] = a[i * 4] * b[j] + a[i * 4 + 1] * b[4 + j] + a[i * 4 + 2] * b[8 + j] + a[i * 4 + 3] * b[12 + j]; memcpy(o, r, 64); }
static void identity(float* m) { memset(m, 0, 64); m[0] = m[5] = m[10] = m[15] = 1; }
#define g_rider_nodes (gfx_facts()->rider_nodes)
#define g_rider_name (gfx_facts()->rider_name)
#define g_rider_parent (gfx_facts()->rider_parent)
static struct {
    fmt_buf file;
    int tried, ntracks, root, fps, trans_rate, frames, row_base, stride;
    float length;
    const uint8_t* data;
    int track[96]; /* of each hierarchy node; -1 none */
} g_idle;

static int le32(const uint8_t* p) { int v; memcpy(&v, p, 4); return v; }

static int idle_load(void) {
    if (g_idle.tried) return g_idle.data != NULL;
    g_idle.tried = 1;
    fmt_install* in = fmt_install_open(""); const fmt_database* d = in ? fmt_install_db(in, "RiderUIAnimations") : NULL; const fmt_asset* as = d ? fmt_package_find(fmt_db_package(d, "Base"), "SC_RU_HC_Anim_NoLoop_01", "anim") : NULL;
    if (!as || fmt_install_read(in, as, &g_idle.file)) { say("no idle animation"); return 0; }
    const uint8_t* b = g_idle.file.data;
    const size_t size = g_idle.file.size;
    if (size < 80 || le32(b) != -11 || le32(b + 4) != 0x12345678) return 0;
    const int data_size = le32(b + 8);
    g_idle.ntracks = le32(b + 12);
    if (g_idle.ntracks <= 0 || g_idle.ntracks > 128) return 0;
    size_t p = 16;
    const char* names[128];
    for (int i = 0; i < g_idle.ntracks; i++) {
        if (p + 4 > size) return 0;
        const int n = le32(b + p);
        p += 4;
        if (n <= 0 || n >= 256 || p + (size_t)n > size) return 0;
        names[i] = (const char*)b + p;
        p += (size_t)n;
    }
    if (p + 64 + (size_t)data_size != size) return 0;
    const uint8_t* k = b + p;
    g_idle.root = le32(k + 4);
    g_idle.fps = le32(k + 8);
    g_idle.trans_rate = le32(k + 12);
    memcpy(&g_idle.length, k + 16, 4);
    g_idle.row_base = le32(k + 28);
    g_idle.frames = le32(k + 32);
    g_idle.stride = (g_idle.ntracks + 1) & ~1;
    if (le32(k + 36) != g_idle.ntracks || le32(k + 40) != g_idle.ntracks || g_idle.frames <= 0 || g_idle.length <= 0 || g_idle.row_base <= 0 ||
        le32(k + 44) != 16 * (g_idle.row_base + g_idle.ntracks) || le32(k + 44) + 8 * g_idle.stride * g_idle.frames != data_size) return 0;
    for (int i = 0; i < 96; i++) {
        g_idle.track[i] = -1;
        for (int t = 0; i < g_rider_nodes && t < g_idle.ntracks; t++)
            if (!strcmp(names[t], g_rider_name[i])) { g_idle.track[i] = t; break; }
    }
    g_idle.data = k + 64;
    return 1;
}

/* the bones' world matrices at time t, hung on root */
static void idle_pose(float t, const float root[16], float out[][16]) {
    t = fmodf(t, g_idle.length);
    const float f = (float)g_idle.fps * t;
    int frame = (int)f;
    if (frame > g_idle.frames - 1) frame = g_idle.frames - 1;
    const int next = frame + 1 >= g_idle.frames ? frame : frame + 1;
    const float frac = next == frame ? 0 : f - (float)frame;
    const uint8_t* rot = g_idle.data + 16 * (g_idle.row_base + g_idle.ntracks);
    for (int i = 0; i < g_rider_nodes; i++) {
        float local[16];
        identity(local);
        const int tr = g_idle.track[i];
        if (tr >= 0) {
            float a[4], c[4], q[4], d = 0, v[3];
            for (int j = 0; j < 4; j++) {
                int16_t x, y;
                memcpy(&x, rot + 8 * (g_idle.stride * frame + tr) + 2 * j, 2);
                memcpy(&y, rot + 8 * (g_idle.stride * next + tr) + 2 * j, 2);
                a[j] = x * 3.0518509e-05f;
                c[j] = y * 3.0518509e-05f;
                d += a[j] * c[j];
            }
            float len = 0; /* frames are 1/30 s apart: a normalised blend matches the slerp to well under a pixel */
            for (int j = 0; j < 4; j++) { q[j] = a[j] + ((d < 0 ? -c[j] : c[j]) - a[j]) * frac; len += q[j] * q[j]; }
            len = len > 1e-8f ? 1 / sqrtf(len) : 0;
            const float qx = q[0] * len, qy = q[1] * len, qz = q[2] * len, qw = q[3] * len;
            const float x2 = qx * 2, y2 = qy * 2, z2 = qz * 2, xx = qx * x2, yy = qy * y2, zz = qz * z2, xy = qy * x2, xz = qz * x2, yz = qz * y2, wx = qw * x2, wy = qw * y2, wz = qw * z2;
            local[0] = 1 - (zz + yy); local[1] = xy + wz; local[2] = xz - wy;
            local[4] = xy - wz; local[5] = 1 - (zz + xx); local[6] = yz + wx;
            local[8] = xz + wy; local[9] = yz - wx; local[10] = 1 - (yy + xx);
            memcpy(v, g_idle.data + 16 * (g_idle.row_base + tr), 12);
            if (tr == g_idle.root) {
                const float at = (float)g_idle.trans_rate * t;
                int r0 = (int)at;
                if (r0 > g_idle.row_base - 1) r0 = g_idle.row_base - 1;
                const int r1 = r0 + 1 >= g_idle.row_base ? r0 : r0 + 1;
                const float g = r1 == r0 ? 0 : at - (float)r0;
                float m0[3], m1[3];
                memcpy(m0, g_idle.data + 16 * r0, 12);
                memcpy(m1, g_idle.data + 16 * r1, 12);
                for (int j = 0; j < 3; j++) v[j] = m0[j] * (1 - g) + m1[j] * g;
            }
            memcpy(local + 12, v, 12);
        }
        const int pr = g_rider_parent[i];
        mul(local, pr < 0 ? root : out[pr], out[i]);
    }
}

void models_preview(const float vp[16], int place, const float from[3]) {
    const gfx_shown* g = gfx_facts(); if (!g->bikes && !g->riders) return; float lamp[4];
    const float len = sqrtf(from[0] * from[0] + from[1] * from[1] + from[2] * from[2]); for (int i = 0; i < 3; i++) lamp[i] = from[i] / len * 0.65f; lamp[3] = 0.8f; /* fitted to the original's screens */
    static float bike[96][16], rider[96][16]; static double began; const double now = now_ms() / 1000; if (!began) began = now;
    static const float tc = 0.8535f, ts = 0.5210f; const float turn[16] = {tc, 0, -ts, 0, 0, 1, 0, 0, ts, 0, tc, 0, 1.12f, 0, -0.97f, 1};
    for (int i = 0; i < g->bike_nodes; i++) { memcpy(bike[i], g->bike_rest[i], 64); bike[i][13] -= g->bike_floor; if (g->is_mx && place != 3) mul(bike[i], turn, bike[i]); }
    if (g->riders && place != 3 && idle_load()) {
        const float c = 0.8191520f, n = -0.5735764f; float root[16] = {c, 0, -n, 0, 0, 1, 0, 0, n, 0, c, 0, 0, 0, 0, 1}; idle_pose(0, root, rider);
        float xmin = 1e9f, zmin = 1e9f, low = 1e9f, rest_low = 1e9f;
        for (int i = 0; i < g->rider_nodes; i++) { if (g_idle.track[i] < 0) continue; xmin = fminf(xmin, rider[i][12]); zmin = fminf(zmin, rider[i][14]); low = fminf(low, rider[i][13]); rest_low = fminf(rest_low, g->rider_rest[i][13]); }
        const float flesh = 0.25f;
        if (place != 2 && g->bikes) { root[12] = g->bike_xmax + 0.8f - (xmin - flesh); root[14] = g->bike_zmax + 0.6f - (zmin - flesh); } else if (place != 2) { root[12] = 3.3f; root[14] = 2.4f; }
        if (g->is_mx && place != 2) { float fx = 0, fz = 0; int nf = 0; for (int i = 0; i < g->rider_nodes; i++) if (g_idle.track[i] >= 0 && rider[i][13] < low + 0.6f) fx += rider[i][12], fz += rider[i][14], nf++; if (nf) root[12] = -1.89f - fx / nf, root[14] = 0.98f - fz / nf; }
        root[13] = -(low - (rest_low - g->rider_floor)); idle_pose((float)(now - began), root, rider);
    }
    gfx_body(bike, g->bikes && place != 2 ? g->bike_nodes : 0, rider, g->riders && place != 3 ? g->rider_nodes : 0, vp, lamp);
}
