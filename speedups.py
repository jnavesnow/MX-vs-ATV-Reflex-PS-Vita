#!/usr/bin/env python3
"""SHIELD speed edits, applied to the generated sources after ../vita-port/compat/patch_sources.py. None may change a result."""
import pathlib, sys
gen = pathlib.Path(sys.argv[1])
def edit(name, old, new):
    p = gen / name
    s = p.read_text()
    if s.count(old) != 1:
        sys.exit(f"speedups: {name}: anchor found {s.count(old)} times: {old!r}")
    p.write_text(s.replace(old, new))
# every multiply went through a volatile (a store and a load); a register barrier keeps the compiler just as blind
edit("src/rx_x86.h", "{ volatile float vb = b; return rx_nan_rule(a * vb, a, b); }",
     '{\n#if defined(__arm__)\n    float vb = b; __asm__("" : "+t"(vb));\n#else\n    volatile float vb = b;\n#endif\n    return rx_nan_rule(a * vb, a, b); }')
# nearbyint saves and restores the float environment; rint differs only in the inexact flag, which nothing reads
edit("src/rx_x86.h", "double r = nearbyint(x);", "double r = __builtin_rint(x);")
# 4-float vectors: one address translation and one block copy, not four
edit("src/rx_mem.h", "static inline rx_v4 rx_ld4(rx_addr a) { rx_v4 r; for (int i = 0; i < 4; i++) r.v[i] = rx_bf(rx_rd32(a + 4u * (uint32_t)i)); return r; }",
     "static inline rx_v4 rx_ld4(rx_addr a) { rx_v4 r; RX_WATCH_RD(a, 16); memcpy(r.v, rx_host(a), 16); return r; }")
edit("src/rx_mem.h", "static inline void rx_st4(rx_addr a, rx_v4 x) { for (int i = 0; i < 4; i++) rx_wr32(a + 4u * (uint32_t)i, rx_fb(x.v[i])); }",
     "static inline void rx_st4(rx_addr a, rx_v4 x) { RX_WATCH_WR(a, 16); memcpy(rx_host(a), x.v, 16); }")
# asset streams were copied a byte at a time
edit("game/build_stream.c", "    for (uint32_t k = 0; k < n; k++) {\n        uint8_t b = 0;",
     "    if (n && s->pos <= s->size && n <= s->size - s->pos && rx_host(dst + n - 1) == rx_host(dst) + (n - 1)) {\n"
     "        memcpy(rx_host(dst), s->data + s->pos, n);\n        s->pos += n;\n        return;\n    }\n"
     "    for (uint32_t k = 0; k < n; k++) {\n        uint8_t b = 0;")
# the frame cap busy-waits on a virtual clock (10 us a read): about 1,667 spins of software x87 division a frame. Jump to
# just short of the end; the last reads run as before, so the frame ends on the same tick.
edit("game/loop_platform.c", "static uint32_t host_qpc(rx_addr out) {",
     "void loop_virtual_skip(uint64_t to) {\n    extern void rx_host_clock_skip(uint64_t to);\n    if (!rx_loop_host.qpc && !rx_loop_host.qpf) { if (to > g_clock) g_clock += (to - g_clock) / 100 * 100; }\n    else rx_host_clock_skip(to);\n}\nstatic uint32_t host_qpc(rx_addr out) {")
edit("game/loop_engine.c", "        do {\n            loop_qpc(counter2);",
     "        extern void loop_virtual_skip(uint64_t to);\n        if (cap > 0.0f && cap < 1.0f) loop_virtual_skip(rx_rd64(engine + 0x68) + (uint64_t)((double)cap * (double)rx_rd64(freq)) - 1000);\n        do {\n            loop_qpc(counter2);")
# 4-float add / sub / mul: one NaN test for the four (any NaN, or inf - inf in the test, takes the exact lane-by-lane path)
for fn, op in ():  # tried: one NaN test per four lanes; same results, slower on the SHIELD
    edit("game/phys_vec.h", f"static inline rx_v4 v4_{fn}(rx_v4 a, rx_v4 b) {{ for (int i = 0; i < 4; i++) a.v[i] = phys_{fn}(a.v[i], b.v[i]); return a; }}",
         f"static inline rx_v4 v4_{fn}(rx_v4 a, rx_v4 b) {{\n    rx_v4 r;\n    for (int i = 0; i < 4; i++) r.v[i] = a.v[i] {op} b.v[i];\n"
         "    const float t = (r.v[0] + r.v[1]) + (r.v[2] + r.v[3]);\n    if (__builtin_expect(t == t, 1)) return r;\n"
         f"    for (int i = 0; i < 4; i++) a.v[i] = phys_{fn}(a.v[i], b.v[i]);\n    return a;\n}}")
# HALF-RATE ANIMATION (a trial, off unless RX_ANIM_HALF=1): in a race, every other step the animation clocks and events run
# but no bone pose is sampled or written
edit("game/anim_character.c", "static void sample_rotations(rx_addr c, rx_addr m, rx_addr slot, float time, rx_addr q, rx_addr locate, int motion_at) {\n",
     "int rx_anim_skip;\nstatic void sample_rotations(rx_addr c, rx_addr m, rx_addr slot, float time, rx_addr q, rx_addr locate, int motion_at) {\n    if (rx_anim_skip) return;\n")
p = gen / "game/anim_character.c"
s = p.read_text()
if s.count("i < I32(m, 0x18); i++") < 2:
    sys.exit("speedups: translation loops not found")
head, _, tail = s.partition("i < I32(m, 0x18); i++")
p.write_text(head + "i < I32(m, 0x18); i++" + tail.replace("i < I32(m, 0x18); i++", "i < (rx_anim_skip ? 0 : I32(m, 0x18)); i++"))
edit("api/rx_session.c", "    s->last_dt = dt;\n    struct frame_call call",
     "    s->last_dt = dt;\n    {\n        extern int rx_anim_skip;\n        static int half = -1;\n        extern int rx_step_unseen;\n"
     "        if (half < 0) { const char* e = getenv(\"RX_ANIM_HALF\"); half = e && *e == '1'; }\n"
     "        rx_anim_skip = half && s->state == RX_SESSION_RACING && rx_step_unseen;\n    }\n    struct frame_call call")
# REWRITE 1: the scene-node matrix product (node_mul.h). RX_NODE_CHECK also runs the old math and counts differences.
(gen / "game/node_mul.h").write_text((pathlib.Path(__file__).parent / "node_mul.h").read_text())
edit("game/world_node.c", "/* World = Local x World(parent) of rec, form b",
     '#include <stdio.h>\n#include "node_mul.h"\n'
     "static inline void node_product(rx_addr L, const rx_v4 R[4], rx_v4 out[4], int form_a) {\n"
     "    rx_v4 l[4]; load_rows(L, l);\n    node_mul(l, R, out, form_a);\n"
     "#ifdef RX_NODE_CHECK\n"
     "    static unsigned long calls, bad;\n    rx_v4 ref[4];\n"
     "    for (int i = 0; i < 4; i++) ref[i] = form_a ? row_form_a(l[i], R) : row_form_b(l[i], R);\n"
     "    if (memcmp(ref, out, sizeof ref)) bad++;\n"
     '    if (++calls % 20000 == 0) fprintf(stderr, "node check: %lu products, %lu differ\\n", calls, bad);\n'
     "#endif\n}\n\n/* World = Local x World(parent) of rec, form b")
edit("game/world_node.c", "for (int i = 0; i < 4; i++) out[i] = row_form_b(v4_ld(L + 16u * (uint32_t)i), R);", "node_product(L, R, out, 0);")
edit("game/world_node.c", "for (int i = 0; i < 4; i++) out[i] = row_form_a(v4_ld(L + 16u * (uint32_t)i), R);", "node_product(L, R, out, 1);")
# REWRITE 2: animation key blending. (a) sin's quotient rounds with the chip's own instruction, not through double;
# (b) the slerp does its arithmetic plain and tests for NaN once, taking the old exact path if it finds one.
edit("game/phys_math.c", "static float sin_lane(float x) {",
     "/* rx_cvt for |q| < 2^23: round in the current mode (nearest even) */\n"
     "static inline int32_t phys_round_i32(float q) {\n#if defined(__arm__)\n    float r; __asm__(\"vcvtr.s32.f32 %0, %1\" : \"=t\"(r) : \"t\"(q)); return (int32_t)rx_fb(r);\n"
     "#else\n    return rx_cvt(q);\n#endif\n}\nstatic float sin_lane(float x) {")
edit("game/phys_math.c", "rx_v4 phys_quat_slerp(rx_v4 q0, rx_v4 q1, rx_v4 t) {",
     """__attribute__((noinline)) rx_v4 phys_quat_slerp_exact(rx_v4 q0, rx_v4 q1, rx_v4 t);
rx_v4 phys_quat_slerp(rx_v4 q0, rx_v4 q1, rx_v4 t) {
    const float dot = (q0.v[1] * q1.v[1] + q0.v[3] * q1.v[3]) + (q0.v[0] * q1.v[0] + q0.v[2] * q1.v[2]);
    const float sign = dot < 0.0f ? -1.0f : 1.0f;
    const float cosine = sign * dot;
    const int curved = cosine < rx_bf(0x3f7fff58);
    const float w0 = rx_bf(rx_fb(t.v[1]) ^ 0x80000000u) + 1.0f, w1 = t.v[0] + 0.0f;
    float k0 = w0, k1 = w1;
    if (curved) {
        const float sine = __builtin_sqrtf(1.0f - cosine * cosine);
        const float angle = atan2_lane(sine, cosine, NULL);
        k0 = sin_lane(angle * w0) / sine;
        k1 = sin_lane(angle * w1) / sine;
    }
    const float k1s = k1 * sign;
    rx_v4 r;
    float test = 0.0f;
    for (int i = 0; i < 4; i++) { r.v[i] = k1s * q1.v[i] + k0 * q0.v[i]; test += r.v[i]; }
    if (__builtin_expect(test != test, 0)) return phys_quat_slerp_exact(q0, q1, t);
    return r;
}
rx_v4 phys_quat_slerp_exact(rx_v4 q0, rx_v4 q1, rx_v4 t) {""")
# (both sine routines; their 2^23 guard is what makes phys_round_i32 valid)
p = gen / "game/phys_math.c"
s = p.read_text()
if s.count("float turns = fits ? (float)rx_cvt(q) : q;") != 2:
    sys.exit("speedups: sine rounding sites not found")
p.write_text(s.replace("float turns = fits ? (float)rx_cvt(q) : q;", "float turns = fits ? (float)phys_round_i32(q) : q;"))
# the session's own clock (h_qpc: 100 ticks a read after the first) is the one the game actually waits on
edit("game/loop_hostinput.c", "static uint64_t h_qpf(void) { return RX_HOST_QPF; }",
     "static uint64_t h_qpf(void) { return RX_HOST_QPF; }\nvoid rx_host_clock_skip(uint64_t to) {\n    if (rx_loop_host.qpc == h_qpc && to > g_clock.now) g_clock.now += (to - g_clock.now) / 100 * 100;\n}")
# UNSEEN STEPS: a step the front end will not draw skips the data of the character entities' render copy (entity+0x210 -> +0x250;
# the crowd, 1.3 MB a step). The source's evaluation, the flags and memcpy's stack frame stay. Vehicles are not touched: the AI
# reads theirs. rx_copy_skip: 0 copy, 1 skip, 2 fill with junk (a test that nothing reads it)
edit("game/crt_string.c", "rx_addr crt_memcpy(rx_addr d, rx_addr s, uint32_t n) {",
     "void crt_memcpy_frame_only(rx_addr d, rx_addr s, uint32_t n) { crt_move_frame(d, s, n); }\nrx_addr crt_memcpy(rx_addr d, rx_addr s, uint32_t n) {")
edit("game/anim_node.c", "static void copy_block(rx_addr d, rx_addr s, uint32_t bytes, rx_addr ret, const uint32_t regs[4]) {",
     "int rx_copy_skip, rx_step_unseen;\nextern void crt_memcpy_frame_only(rx_addr d, rx_addr s, uint32_t n);\n"
     "static void copy_block(rx_addr d, rx_addr s, uint32_t bytes, rx_addr ret, const uint32_t regs[4], int skip) {")
edit("game/anim_node.c", "    crt_memcpy(d, s, bytes);\n",
     "    if (!skip) crt_memcpy(d, s, bytes);\n    else {\n        crt_memcpy_frame_only(d, s, bytes);\n"
     "        if (skip == 2) for (uint32_t k = 0; k < bytes; k += 4) SU32(d, k, 0x7fc00000u);\n    }\n")
edit("game/anim_node.c", "void rx_nodeset_copy_from(rx_addr dst, rx_addr src) {\n",
     "static void copy_from(rx_addr dst, rx_addr src, int skip) {\n")
p = gen / "game/anim_node.c"
s = p.read_text()
if s.count(", regs);") != 5:
    sys.exit("speedups: copy_block calls not found")
p.write_text(s.replace(", regs);", ", regs, skip);"))
edit("game/anim_node.c", "RX_FUNCTION(0x007dd930, rx_nodeset_copy_from)",
     "void rx_nodeset_copy_from(rx_addr dst, rx_addr src) { copy_from(dst, src, 0); }\n"
     "void rx_nodeset_copy_from_unseen(rx_addr dst, rx_addr src) { copy_from(dst, src, rx_copy_skip); }\n"
     "RX_FUNCTION(0x007dd930, rx_nodeset_copy_from)")
edit("game/anim_scenario_rider.c", "ANIM_CALL_FRAME(4); rx_nodeset_copy_from(e + 0x1c0, e + 0x180);",
     "extern void rx_nodeset_copy_from_unseen(rx_addr dst, rx_addr src);\n    ANIM_CALL_FRAME(4); rx_nodeset_copy_from_unseen(e + 0x1c0, e + 0x180);")
# the front end calls this before each step: drawn = 0 for all but the last of the steps of one picture
p = gen / "api/rx_session.c"
p.write_text(p.read_text() + "\nRX_API int rx_session_set_step_drawn(struct rx_session* s, int drawn) {\n    extern int rx_copy_skip, rx_step_unseen;\n"
             "    if (!session_ok(s)) return 1;\n    rx_copy_skip = rx_step_unseen = !drawn;\n    return 0;\n}\n")
# measuring only (RX_MESH_PROBE): which vertex / index buffers and textures the core creates, and whether they are filled
edit("src/rx_d3d.c", "static rx_addr new_texture(", "static unsigned g_ntex;\nstatic rx_addr new_texture(")
edit("src/rx_d3d.c", "static uint32_t d_create_buffer(const uint32_t* a, int vb) {",
     "#ifdef RX_MESH_PROBE\nstatic struct { uint32_t o, vb; } g_mp[65536]; static unsigned g_nmp;\n"
     "static void mp_report(void) {\n    unsigned n[2] = {0}, full[2] = {0}; unsigned long long by[2] = {0}, fby[2] = {0};\n"
     "    for (unsigned i = 0; i < g_nmp; i++) { uint32_t o = g_mp[i].o, size = U32(o, O_SIZE), d = U32(o, O_DATA); int v = g_mp[i].vb, nz = 0;\n"
     "        for (uint32_t k = 0; k + 4 <= size && !nz; k += 4) nz = U32(d, k) != 0;\n        n[v]++; by[v] += size; if (nz) { full[v]++; fby[v] += size; } }\n"
     "    fprintf(stderr, \"index buffers %u (%llu KB), filled %u (%llu KB)\\nvertex buffers %u (%llu KB), filled %u (%llu KB)\\ntextures %u\\n\",\n"
     "            n[0], by[0] >> 10, full[0], fby[0] >> 10, n[1], by[1] >> 10, full[1], fby[1] >> 10, g_ntex);\n"
     "    for (unsigned i = 0, shown = 0; i < g_nmp && shown < 12; i += 97) if (g_mp[i].vb) { shown++; uint32_t o = g_mp[i].o, d = U32(o, O_DATA);\n"
     "        fprintf(stderr, \"  vb size %u fvf %x usage %x:\", U32(o, O_SIZE), U32(o, O_FVF), U32(o, O_USAGE));\n"
     "        for (int k = 0; k < 8; k++) fprintf(stderr, \" %08x\", U32(d, 4 * k));\n        fprintf(stderr, \"\\n\"); }\n}\n"
     "#endif\nstatic uint32_t d_create_buffer(const uint32_t* a, int vb) {")
edit("src/rx_d3d.c", "    SU32(a[5], 0, b);\n    return 0;\n}",
     "    SU32(a[5], 0, b);\n#ifdef RX_MESH_PROBE\n    if (!g_nmp) atexit(mp_report);\n    if (g_nmp < 65536) { g_mp[g_nmp].o = b; g_mp[g_nmp++].vb = vb; }\n#endif\n    return 0;\n}")
edit("src/rx_d3d.c", "    rx_addr t = new_object(RX_D3D_VT_TEXTURE, RX_D3D_TEXTURE);",
     "#ifdef RX_MESH_PROBE\n    g_ntex++;\n#endif\n    rx_addr t = new_object(RX_D3D_VT_TEXTURE, RX_D3D_TEXTURE);")
# The terrain readback's copy-what-changed shortcut only started once the deformation pass had stamped something: until then (bikes still at
# the gate) every step copied the whole 16 MB surface, and the export compared all of it again. Register the surface at its first full copy;
# the pass, Clear and writing locks report their writes as before, so nothing stamped = nothing to copy. RX_D3D_VERIFY=1 checks it.
edit("src/rx_d3d.c", "d3d_track* t = track_find(db, 0);   /* announced by the deformation pass",
     "d3d_track* t = track_find(db, n >= (4u << 20) && U32(owner_of(a[1]), O_FMT) == RX_D3DFMT_R32F);   /* announced by the deformation pass")
# VEHICLE SELECT: what VehicleSelect:End does, MXTableHelper:EquipVehicle( row, id, owner ) on the local player's Player List row,
# between EnsureLocalPlayers and SetupEvent (the order OpenReflex's boot.cpp has). Nothing set = the load as before.
edit("api/rx_session.c", "    rx_ensure_local_players(0, 0);\n    rx_ensure_local_players(0, 0);\n    rx_setup_event(ui);",
     "    rx_ensure_local_players(0, 0);\n    rx_ensure_local_players(0, 0);\n    { void rx_equip_before_setup(void); rx_equip_before_setup(); }\n    rx_setup_event(ui);")
p = gen / "api/rx_session.c"
p.write_text(p.read_text() + """
static int g_equip_owner = -1, g_equip_id;
RX_API int rx_session_set_vehicle(struct rx_session* s, int32_t owner, int32_t owner_vehicle_id) {
    if (!session_ok(s) || s->spec_loaded) return 1;
    g_equip_owner = owner;
    g_equip_id = owner_vehicle_id;
    return 0;
}
void rx_equip_before_setup(void) {
    extern void rx_table_equip_vehicle(uint32_t owner, uint32_t row, uint32_t owner_vehicle_id);
    if (g_equip_owner < 0) return;
    const rx_addr sp = rx_sp();
    rx_set_sp(sp - 8);
    const rx_addr ref = rx_player_table_row(0);
    rx_set_sp(sp - 12);
    rx_table_equip_vehicle((uint32_t)g_equip_owner, U32(ref, 0), (uint32_t)g_equip_id);
    rx_set_sp(sp);
}
""")

# the test ride (the practice lot) rides the chosen vehicle too
edit("api/test_drive_session.inc", "    rx_ensure_local_players(0, 0);\n    const rx_addr ui",
     "    rx_ensure_local_players(0, 0);\n    { void rx_equip_before_setup(void); rx_equip_before_setup(); }\n    const rx_addr ui")
# START SEQUENCE: export only the actors the viewer draws (the board holder), not all 1400 each frame
edit("api/rx_session.c", "int rx_session_ambient_entities(struct rx_session* s, rx_ambient_entity* out, uint32_t max, float* matrices,",
     "int rx_ambient_only[256], rx_ambient_nonly; /* entity ids; 0 = all */\nint rx_session_ambient_entities(struct rx_session* s, rx_ambient_entity* out, uint32_t max, float* matrices,")
edit("api/rx_session.c", "            rx_ambient_entity e;\n            if (!ambient_entity_write(s, o, &e,",
     "            if (rx_ambient_nonly) {\n                int wanted = 0;\n                for (int k = 0; k < rx_ambient_nonly; k++) wanted |= rx_ambient_only[k] == I32(a, 0x14);\n                if (!wanted) continue;\n            }\n            rx_ambient_entity e;\n            if (!ambient_entity_write(s, o, &e,")
