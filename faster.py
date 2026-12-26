#!/usr/bin/env python3
"""Same results, less work on a Cortex-A9 (no integer divide, slow double divide), and a stopwatch per stage. After trim.py."""
import pathlib, re, sys
gen = pathlib.Path(sys.argv[1])
def edit(name, old, new, n=1):
    p = gen / name
    s = p.read_text()
    if s.count(old) != n:
        sys.exit(f"faster: {name}: anchor found {s.count(old)} times: {old!r}")
    p.write_text(s.replace(old, new))

# ---- the ruts (fx_deform.c): bytes to floats from a table, texel addresses once a texel, a row's edge terms once a row
D = "game/fx_deform.c"
edit(D, "static inline float u8f(uint8_t c) { return f32((double)c / 255.0); }",
     "static float g_u8f[256];\nstatic inline float u8f(uint8_t c) { return g_u8f[c]; }\nstatic void u8f_init(void) { if (g_u8f[255] == 0.0f) for (int c = 0; c < 256; c++) g_u8f[c] = f32((double)c / 255.0); }")
edit(D, "    const double x0 = floor(x), y0 = floor(y);\n    const double fx = x - x0, fy = y - y0;\n    const long ix = (long)x0, iy = (long)y0;\n",
     "    long ix = (long)x, iy = (long)y; ix -= (double)ix > x; iy -= (double)iy > y;   /* floor */\n    const double fx = x - (double)ix, fy = y - (double)iy;\n"
     "    int i0, i1, j0, j1;\n"
     "    if (!((w & (w - 1)) | (h & (h - 1)))) { i0 = (int)ix & (w - 1); i1 = (int)(ix + 1) & (w - 1); j0 = (int)iy & (h - 1); j1 = (int)(iy + 1) & (h - 1); }\n"
     "    else { i0 = (int)(((ix % w) + w) % w); i1 = (int)((((ix + 1) % w) + w) % w); j0 = (int)(((iy % h) + h) % h); j1 = (int)((((iy + 1) % h) + h) % h); }\n"
     "    const uint8_t *p00 = m->rgb + (j0 * w + i0) * 3, *p10 = m->rgb + (j0 * w + i1) * 3, *p01 = m->rgb + (j1 * w + i0) * 3, *p11 = m->rgb + (j1 * w + i1) * 3;\n")
edit(D, "#define FETCH(i, j, c) u8f(m->rgb[(size_t)((((j) % h) + h) % h * w + (((i) % w) + w) % w) * 3 + (size_t)(c)])\n", "")
edit(D, "const double t00 = FETCH(ix, iy, c), t10 = FETCH(ix + 1, iy, c), t01 = FETCH(ix, iy + 1, c), t11 = FETCH(ix + 1, iy + 1, c);",
     "const double t00 = u8f(p00[c]), t10 = u8f(p10[c]), t01 = u8f(p01[c]), t11 = u8f(p11[c]);")
edit(D, "#undef FETCH\n", "")
edit(D, "    memset(tiles, 0, sizeof tiles);\n    const float half", "    u8f_init();\n    const float half")
edit(D, "    const int cmax = W / 128 - 1, rmax = W / 32 - 1;\n", "    const int cmax = W / 128 - 1, rmax = W / 32 - 1;\n    memset(tiles, 0, sizeof tiles[0] * (size_t)(cmax < 255 ? cmax + 1 : 256));   /* the only columns used */\n")
edit(D, "            const double py = iy + 0.5;\n",
     "            const double py = iy + 0.5;\n            double along[3]; for (int k = 0; k < 3; k++) along[k] = edges[k].dx * (py - edges[k].ay);\n")
edit(D, "const double e = edges[k].dx * (py - edges[k].ay) - edges[k].dy * (px - edges[k].ax);", "const double e = along[k] - edges[k].dy * (px - edges[k].ax);")
edit(D, "ok = 0; else lam[k] = e / area;", "ok = 0; else lam[k] = e;")
edit(D, "                const double l0 = lam[inv[0]]", "                for (int k = 0; k < 3; k++) lam[k] /= area;\n                rx_texels++;\n                const double l0 = lam[inv[0]]")
edit(D, "static inline double snap(double v)", "uint32_t rx_texels; /* dug since the host cleared it */\nstatic inline double snap(double v)")

# ---- a node's local rotation as a quaternion: worked out again only when the rotation changed (the rider's reach asks ~100 times a step)
edit("game/anim_node.c", "void rx_node_local_rotation(rx_addr rec, rx_addr out) { anim_matrix_to_quat(node_local_matrix(rec), out); }",
     """void rx_node_local_rotation(rx_addr rec, rx_addr out) {
    static struct { uint32_t m[12]; uint32_t q[4]; int set; } kept[32];
    const rx_addr m = node_local_matrix(rec);
    __typeof__(&kept[0]) k = &kept[(m >> 6) & 31];
    if (!k->set || memcmp(k->m, rx_host(m), 48) != 0) {
        memcpy(k->m, rx_host(m), 48); anim_matrix_to_quat(m, out); memcpy(k->q, rx_host(out), 16); k->set = 1;
        return;
    }
    memcpy(rx_host(out), k->q, 16);
}""")

# ---- the ragdoll's joint limits: the 16 sample directions of a joint's limit curve never change, so their sines are kept
V = "game/world_veh_math.c"
edit(V, """        const float u = (float)((double)(float)i * 0.25 /* 0x977868 */);
        const int32_t k = spline_segment(u);
        const float t = (float)((double)u - (double)(float)k);
        const float A = spline_cubic(sp, k, 0xe4, 0xf, t), B = spline_cubic(sp, k, 0x124, 0x13, t);
        const float cA = trig_cos(A), cB = trig_cos(B), sA = trig_sin(A), sB = trig_sin(B);
""", """        const float u = kept->u[i], cA = kept->cA[i], cB = kept->cB[i], sA = kept->sA[i], sB = kept->sB[i];
""")
edit(V, "    float best = 100.0f /* 0x93005c */, best_t", "    const struct spline_kept* kept = spline_samples(sp);\n    float best = 100.0f /* 0x93005c */, best_t")
s = (gen / V).read_text(); i = s.index("/* 0041e080 (ESI = the track spline"); (gen / V).write_text(s[:i] + """struct spline_kept { rx_addr sp; uint32_t rows[32]; float u[16], cA[16], cB[16], sA[16], sB[16]; };
static const struct spline_kept* spline_samples(rx_addr sp) {
    static struct spline_kept all[64]; static unsigned next;
    struct spline_kept* o = NULL;
    for (int i = 0; i < 64; i++) if (all[i].sp == sp) { o = &all[i]; break; }
    if (o && memcmp(o->rows, rx_host(sp + 0xe4), 128) == 0) return o;
    if (!o) o = &all[next++ & 63];
    o->sp = sp; memcpy(o->rows, rx_host(sp + 0xe4), 128);
    for (int32_t i = 0; i < 16; i++) {
        const float u = (float)((double)(float)i * 0.25 /* 0x977868 */);
        const int32_t k = spline_segment(u);
        const float t = (float)((double)u - (double)(float)k);
        const float A = spline_cubic(sp, k, 0xe4, 0xf, t), B = spline_cubic(sp, k, 0x124, 0x13, t);
        o->u[i] = u; o->cA[i] = trig_cos(A); o->cB[i] = trig_cos(B); o->sA[i] = trig_sin(A); o->sB[i] = trig_sin(B);
    }
    return o;
}

""" + s[i:])

# ---- a push or a knock from a rider the core does not simulate (app/riders.inc), as in the SHIELD port; nothing changes unless it is called
def put(name, old, new):
    f = gen / name; t = f.read_text()
    if t.count(old) != 1: sys.exit(f"faster: {name}: {old[:50]!r} found {t.count(old)} times")
    f.write_text(t.replace(old, new))
put("game/bike_sim.c", "void bike_update_fixed_steps(rx_addr S, float frame_dt) {", """static struct { rx_addr sim; float dv[3]; int crash; } port_bump;
void bike_port_bump(rx_addr S, const float dv[3], int crash) { port_bump.sim = S; for (int j = 0; j < 3; j++) port_bump.dv[j] = dv[j]; port_bump.crash = crash; }
void bike_update_fixed_steps(rx_addr S, float frame_dt) {""")
put("game/bike_sim.c", """    bike_sim_vcall(S, 0xc, 0, 0);                                                              /* slot 3 */
""", """    bike_sim_vcall(S, 0xc, 0, 0);                                                              /* slot 3 */
    if (S == port_bump.sim && S) {
        for (uint32_t b = 0; b < 4; b++) for (uint32_t j = 0; j < 3; j++) { const rx_addr v = S + 0x100 + 0xa0u * b + 4u * j; SF32(v, 0, F32(v, 0) + port_bump.dv[j]); }
        if (port_bump.crash) SU32(S, 0x18, 1); /* the flag the original's wreck checker reads */
        port_bump.sim = 0;
    }
""")
put("api/rx_session.c", "int rx_session_bike(struct rx_session* s, rx_bike_state* out) {", """int rx_session_bump(struct rx_session* s, const float dv[3], int32_t crash) {
    void bike_port_bump(rx_addr S, const float dv[3], int crash); if (!session_ok(s) || !dv) return 1;
    const rx_addr p = local_player(), v = p ? U32(p, 0x1ac) : 0, sim = v ? U32(v, 0x234) : 0; if (!sim) return 1; bike_port_bump(sim, dv, crash != 0); return 0;
}
int rx_session_bike(struct rx_session* s, rx_bike_state* out) {""")

# ---- the stopwatch: microseconds a stage took, added up until the host clears them. Inner stages are part of the outer ones.
p = gen / "src/rx_mem.h"
p.write_text(p.read_text() + """
#ifndef __cplusplus
extern uint32_t rx_stage_us[16]; extern uint32_t (*rx_stage_clock)(void);
typedef struct { int i; uint32_t t; } rx_stage;
static inline rx_stage rx_stage_in(int i) { rx_stage s = {i, rx_stage_clock ? rx_stage_clock() : 0}; return s; }
static inline void rx_stage_out(rx_stage* s) { if (rx_stage_clock) rx_stage_us[s->i] += rx_stage_clock() - s->t; }
#define RX_STAGE(i) __attribute__((cleanup(rx_stage_out))) rx_stage rx_stage_here = rx_stage_in(i)
#endif
""")
p = gen / "src/rx_mem.c"
p.write_text(p.read_text() + "\nuint32_t rx_stage_us[16]; uint32_t (*rx_stage_clock)(void);\n")
STAGES = [("game/fx_terrain.c", "rx_fx_terrain_sync"), ("game/phys_rider.c", "phys_rider_crash_update"), ("game/anim_scenario_rider.c", "rx_rider_animation_kick_jobs"),
          ("game/bike_sim.c", "bike_sim_update"), ("game/anim_scene.c", "rx_scene_manager_tick"), ("game/race_activity.c", "rx_players_update_cameras"),
          ("game/race_activity.c", "rx_activity_manager_update"), ("game/world_phys.c", "rx_world_solver_dispatch"), ("game/loop_engine.c", "rx_engine_update")]
for i, (name, fn) in enumerate(STAGES):   # the names are in app/main.c
    s = (gen / name).read_text(); m = re.findall(r"^[a-z][^;\n]*\b" + fn + r"\([^;\n]*\{\n", s, re.M)
    if len(m) != 1: sys.exit(f"faster: {fn}: found {len(m)} times")
    (gen / name).write_text(s.replace(m[0], m[0] + f"    RX_STAGE({i});\n"))
