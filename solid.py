#!/usr/bin/env python3
"""The other players of a multiplayer race as solid bodies in our own core: the original's own collision of one vehicle with another (0076bf60, DynObj_CollideAll),
run between our vehicle and up to three that are not simulated here. Where they are, and how fast, comes from the host (rx_solids). After faster.py."""
import pathlib, sys
gen = pathlib.Path(sys.argv[1])
def put(name, old, new):
    f = gen / name; t = f.read_text()
    if t.count(old) != 1: sys.exit(f"solid: {name}: {old[:60]!r} found {t.count(old)} times")
    f.write_text(t.replace(old, new))
(gen / "include/rx_solid.h").write_text("""#pragma once
#include <stdint.h>
/* another player's vehicle: where its body is, how it is turned (x y z w), how fast (ft/s) and how it spins (its own axes, radians/s). Out: what the hits gave it, added up until read; hits: steps in contact */
typedef struct { int32_t on; float at[3], turn[4], vel[3], spin[3]; float dv[3], dw[3]; int32_t hits; } rx_solid;
#define RX_SOLIDS 3
struct rx_session;
/* what a vehicle's body is made of, for those who ride another kind: boxes and cylinders (sizes as the core keeps them), each turned and placed in the body */
#define RX_SOLID_PARTS 12
typedef struct { int32_t cylinder, flags; float size[20], turn[4], at[4]; } rx_solid_part;
typedef struct { int32_t n, material; float mass, inertia[3], picture[4]; /* how its picture is turned against it, x y z w: an ATV's is 15 degrees nose up */ rx_solid_part part[RX_SOLID_PARTS]; } rx_solid_body;
int rx_session_solids(struct rx_session* s, const rx_solid* o, rx_solid* out); int rx_session_body(struct rx_session* s, float out[13], int32_t* solid); int rx_session_solid_body(struct rx_session* s, rx_solid_body* out);
int rx_session_solid_like(struct rx_session* s, int i, const rx_solid_body* b); int rx_session_solid_hit(struct rx_session* s, const float dv[3], const float dw[3]);
extern rx_solid rx_solids[RX_SOLIDS]; extern float rx_solid_got[6]; /* what they gave ours in the last step: velocity, spin */
""")
anchor = "    WORLD_CALL_SP(4, rx_world_dynobj_collide_all(world));\n    WORLD_CALL_SP(0, rx_world_dynobj_collide_water(world));\n"
put("game/world_phys.c", anchor, anchor.replace("collide_all(world));\n", "collide_all(world));\n    for (int i = 0; i < RX_SOLIDS; i++) if (rx_solids[i].on) { rx_solids_collide(world, dt); break; }\n", 1))
put("game/world_phys.c", "/* the generic dynamic objects (world +0x1960" if False else "/* 0076a010 World_SolverDispatch", """#include <math.h>
#include "rx_solid.h"
void rx_solids_collide(rx_addr world, float dt);
/* 0076a010 World_SolverDispatch""")
f = gen / "game/world_phys.c"; t = f.read_text()
t += """
/* ---- the other players (solid.py) ---- */
rx_solid rx_solids[RX_SOLIDS]; float rx_solid_got[6];
/* the inside of rx_world_dynobj_collide_all's two loops, for one pair; sp: a frame like its */
static int solid_pair(rx_addr world, rx_addr sp, rx_addr A, rx_addr B) {
    const rx_addr pos_a = sp + 0x50, rot_a = sp + 0x40, pos_b = sp + 0xb0, rot_b = sp + 0x80, set = sp + 0xf0, mean = sp + 0xc0, shape_a = U32(A, 0x2c), shape_b = U32(B, 0x2c);
    if ((U32(shape_a, 0x14) >> 3) & 1) return 0;
    v4_st(rot_a, v4_ld(A + 0x40)); v4_st(pos_a, v4_ld(A + 0x50)); v4_st(rot_b, v4_ld(B + 0x40)); v4_st(pos_b, v4_ld(B + 0x50));
    reset_contact_set(set);
    world_contact_dispatch(set, shape_a, pos_a, rot_a, shape_b, pos_b, rot_b, 0, WCTX(.ebx = B, .esi = 0, .edi = A));
    if (U32(set, 0x6a0) == 0) return 0;
    const float speed = v4_len_xzy(v4_ld(A + 0xc0)); int32_t contacts = v4_all3(v4_cmplt(v4_ld(WORLD_ZERO4), v4_splat(speed))) ? 1 : 0;
    const rx_v4 prev_a = v4_ld(A + 0x80), prev_b = v4_ld(B + 0x80);
    world_contacts_average(set, mean, WCTX(.ebx = B, .edi = A));
    WORLD_CALL_SP(8, rx_world_dynamic_contact_response(A, B, mean));
    v4_st(A + 0xb0, v4_add(v4_ld(A + 0xb0), v4_ld(mean)));
    v4_st(A + 0xc0, v4_add(v4_sub(v4_zero(), v4_ld(mean + 0x10)), v4_ld(A + 0xc0)));
    const int32_t n = I32(set, 0); rx_v4 lo = v4_ld(WORLD_ZERO4), hi = lo;
    for (int32_t k = 0; k < n; k++) { const rx_addr p = contact(set, k); const rx_v4 d = v4_mul(v4_ld(p + 0x20), v4_ld(p + 0x10)); hi = v4_max(hi, d); lo = v4_min(lo, d); }
    rx_v4 push = v4_mul(v4_mul(v4_add(lo, hi), v4_splat(F32(0, 0x009cc8a8))), v4_splat(0.5f));
    push = clamp_push(push, v4_ld(U32(B, 0x20) + 0xc0));
    v4_st(B + 0xa0, v4_add(push, v4_ld(B + 0xa0))); v4_st(A + 0xa0, v4_sub(v4_ld(A + 0xa0), push));
    push_event(world, U32(A, 0x34), U32(B, 0x34), 0, 0, sp + 0x6a0, sp + 0x100, rx_fb(v4_len_xzy(v4_sub(v4_ld(A + 0x80), prev_a))), rx_fb(v4_len_xzy(v4_sub(v4_ld(B + 0x80), prev_b))));
    average_and_normalize(A, contacts + 1); return 1;
}
rx_addr rx_solid_ours; /* our vehicle, or 0 (rx_session.c) */
static struct { rx_addr shape; float mass, inertia[3], reach; int32_t material; } solid_bodies[RX_SOLIDS];
static float shape_reach(rx_addr s) { /* no part of it is further from its middle */
    float most = 0; const uint32_t n = (U32(s, 0x30) - U32(s, 0x2c)) >> 2; for (uint32_t i = 0; i < n; i++) { const rx_addr k = U32(U32(s, 0x2c), 4 * i), o = U32(s, 0x5c) + 16 * i; const float r = sqrtf(F32(o, 0) * F32(o, 0) + F32(o, 4) * F32(o, 4) + F32(o, 8) * F32(o, 8)) + F32(k, U32(k, 8) == 4 ? 0x60 : 0x40); if (r > most) most = r; } return most;
}
int rx_solid_body_out(rx_solid_body* b) { /* ours; 0: not one we can tell */
    memset(b, 0, sizeof *b); const rx_addr V = rx_solid_ours; if (!V || !U32(V, 0x17c)) return 0; const rx_addr A = world_handle_object(U32(V, 0x17c), WCTX(.ebx = V)), s = U32(A, 0x2c); if (!s || U32(s, 0) != 0x009767a0u) return 0;
    const uint32_t n = (U32(s, 0x30) - U32(s, 0x2c)) >> 2; if (!n || n > RX_SOLID_PARTS) return 0; b->material = I32(A, 0x24); b->mass = F32(A, 0); for (uint32_t j = 0; j < 3; j++) b->inertia[j] = F32(A, 0x10 + 4 * j);
    for (uint32_t i = 0; i < n; i++) { const rx_addr k = U32(U32(s, 0x2c), 4 * i); rx_solid_part* p = &b->part[i]; if (U32(k, 0) != 0x009766bcu && U32(k, 0) != 0x00976728u) return 0; p->cylinder = U32(k, 0) == 0x00976728u; p->flags = I32(k, 0x14);
        for (uint32_t j = 0; j < 20; j++) p->size[j] = F32(k, 0x20 + 4 * j); if (p->cylinder) p->size[4] = (float)U32(k, 0x30); else p->size[4] = 0; for (uint32_t j = 0; j < 4; j++) p->turn[j] = F32(U32(s, 0x44) + 16 * i, 4 * j), p->at[j] = F32(U32(s, 0x5c) + 16 * i, 4 * j); }
    b->n = (int32_t)n; return 1;
}
int rx_solid_body_in(int i, const rx_solid_body* b) { /* theirs (checked by the host: 1 to 12 parts, sane numbers); 0: no memory */
    const uint32_t n = (uint32_t)b->n, size = 0xb0 + n * (4 + 0x70 + 32) + 32; rx_addr rx_reflex_aligned_alloc(uint32_t); if (!solid_bodies[i].shape && !(solid_bodies[i].shape = rx_reflex_aligned_alloc(0xb0 + RX_SOLID_PARTS * (4 + 0x70 + 32) + 32))) return 0;
    const rx_addr s = solid_bodies[i].shape, turn = (s + 0xb0 + 15) & ~15u, at = turn + 16 * n, part = at + 16 * n, list = part + 0x70 * n; memset(rx_host(s), 0, size);
    SU32(s, 0, 0x009767a0u); SU32(s, 4, 1); SU32(s, 8, 0x8000); SU32(s, 0xc, 1); SU32(s, 0x10, 9); SU32(s, 0x14, 4); /* as 00769160 and the vehicles leave it */
    SU32(s, 0x2c, list); SU32(s, 0x30, list + 4 * n); SU32(s, 0x34, list + 4 * n); SU32(s, 0x44, turn); SU32(s, 0x48, turn + 16 * n); SU32(s, 0x4c, turn + 16 * n);
    for (uint32_t o = 0x5c; o <= 0x74; o += 0x18) SU32(s, o, at), SU32(s, o + 4, at + 16 * n), SU32(s, o + 8, at + 16 * n);
    for (uint32_t k = 0; k < n; k++) { const rx_solid_part* p = &b->part[k]; const rx_addr c = part + 0x70 * k; SU32(list, 4 * k, c); SU32(c, 0, p->cylinder ? 0x00976728u : 0x009766bcu); SU32(c, 8, p->cylinder ? 8 : 4); SU32(c, 0xc, 1); SU32(c, 0x10, 1); SU32(c, 0x14, (uint32_t)p->flags);
        for (uint32_t j = 0; j < 20; j++) SF32(c, 0x20 + 4 * j, p->size[j]); SU32(c, 0x30, p->cylinder ? (uint32_t)p->size[4] : 0); for (uint32_t j = 0; j < 4; j++) SF32(turn + 16 * k, 4 * j, p->turn[j]), SF32(at + 16 * k, 4 * j, p->at[j]); }
    solid_bodies[i].mass = b->mass; memcpy(solid_bodies[i].inertia, b->inertia, 12); solid_bodies[i].material = b->material; solid_bodies[i].reach = shape_reach(s); return 1;
}
void rx_solids_collide(rx_addr world, float dt) {
    const rx_addr V = rx_solid_ours; if (!V || !U32(V, 0x17c) || U32(U32(V, 0x188), 0x20134) != world) return;
    world_frame f = world_frame_enter(0x7a4 + 0xe0, 3, 1); const rx_addr sp = f.esp, B = sp + 0x7b0, A = world_handle_object(U32(V, 0x17c), WCTX(.ebx = V));
    const rx_v4 v0 = v4_ld(A + 0x80), w0 = v4_ld(A + 0x90); const float mine = shape_reach(U32(A, 0x2c));
    for (int i = 0; i < RX_SOLIDS; i++) {
        rx_solid* o = &rx_solids[i]; if (!o->on) continue;
        const float x = o->at[0] - F32(A, 0x40), y = o->at[1] - F32(A, 0x44), z = o->at[2] - F32(A, 0x48);
        const float reach = mine + (solid_bodies[i].shape ? solid_bodies[i].reach : mine); if (x * x + y * y + z * z < reach * reach) { /* the original asks its grid of boxes; no two vehicles touch from further */
            for (uint32_t k = 0; k < 0xe0; k += 4) SU32(B, k, U32(A, k)); /* a vehicle like ours: mass, inertia, material, shape; or what they said of theirs */
            if (solid_bodies[i].shape) { SF32(B, 0, solid_bodies[i].mass); for (uint32_t j = 0; j < 3; j++) SF32(B, 0x10 + 4 * j, solid_bodies[i].inertia[j]); SU32(B, 0x20, U32(A, 0x20) + 0xd0 * (uint32_t)(solid_bodies[i].material - I32(A, 0x24))); SU32(B, 0x24, (uint32_t)solid_bodies[i].material); SU32(B, 0x2c, solid_bodies[i].shape); }
            v4_st(B + 0x40, v4(o->at[0], o->at[1], o->at[2], o->at[2])); v4_st(B + 0x50, v4(o->turn[0], o->turn[1], o->turn[2], o->turn[3]));
            v4_st(B + 0x60, v4(o->vel[0], o->vel[1], o->vel[2], 0)); v4_st(B + 0x70, v4(o->spin[0], o->spin[1], o->spin[2], 0));
            for (uint32_t k = 0x80; k < 0xd0; k += 16) v4_st(B + k, v4_ld(WORLD_ZERO4));
            const int hit = solid_pair(world, sp, A, B) | solid_pair(world, sp, B, A); /* each looks at the other, as in the original */
            if (hit) { o->hits++; for (uint32_t j = 0; j < 3; j++) o->dv[j] += F32(B, 0x80 + 4 * j), o->dw[j] += F32(B, 0x90 + 4 * j); }
        }
        for (int j = 0; j < 3; j++) o->at[j] += o->vel[j] * dt; /* until the host says more */
    }
    const rx_v4 v = v4_sub(v4_ld(A + 0x80), v0), w = v4_sub(v4_ld(A + 0x90), w0); for (int j = 0; j < 3; j++) rx_solid_got[j] = v.v[j], rx_solid_got[3 + j] = w.v[j];
    world_frame_leave(&f);
}
"""
f.write_text(t)
# our vehicle: known where the host sets the others
put("api/rx_session.c", "int rx_session_bump(struct rx_session* s, const float dv[3], int32_t crash) {", """#include "rx_solid.h"
extern rx_addr rx_solid_ours;
int rx_solid_body_out(rx_solid_body* b); int rx_solid_body_in(int i, const rx_solid_body* b);
/* 0: the others are taken over (o: RX_SOLIDS of them; NULL: as they are), and out: what the hits gave them since the last time */
int rx_session_solids(struct rx_session* s, const rx_solid* o, rx_solid* out) {
    if (!session_ok(s)) return 1; const rx_addr p = local_player(); rx_solid_ours = p ? U32(p, 0x1ac) : 0;
    for (int i = 0; i < RX_SOLIDS; i++) { if (out) out[i] = rx_solids[i]; if (o) rx_solids[i] = o[i]; memset(rx_solids[i].dv, 0, sizeof rx_solids[i].dv); memset(rx_solids[i].dw, 0, sizeof rx_solids[i].dw); rx_solids[i].hits = 0; } return 0;
}
/* where our body is as the collision sees it: position, turn, velocity, spin; 1: none */
int rx_session_body(struct rx_session* s, float out[13], int32_t* solid) {
    if (!session_ok(s)) return 1; const rx_addr p = local_player(), V = p ? U32(p, 0x1ac) : 0; if (!V || !U32(V, 0x17c)) return 1; rx_addr phys_body_record(rx_addr h); const rx_addr A = phys_body_record(U32(V, 0x17c));
    for (uint32_t j = 0; j < 3; j++) out[j] = F32(A, 0x40 + 4 * j), out[7 + j] = F32(A, 0x60 + 4 * j), out[10 + j] = F32(A, 0x70 + 4 * j); for (uint32_t j = 0; j < 4; j++) out[3 + j] = F32(A, 0x50 + 4 * j); if (solid) *solid = !((U32(U32(A, 0x2c), 0x14) >> 3) & 1); /* not while the rider lies on the ground */ return 0;
}
/* our body's parts, for the others; theirs for us. 1: it did not work */
int rx_session_solid_body(struct rx_session* s, rx_solid_body* out) { if (rx_session_solids(s, NULL, NULL)) return 1; return !rx_solid_body_out(out); }
int rx_session_solid_like(struct rx_session* s, int i, const rx_solid_body* b) { return !session_ok(s) || i < 0 || i >= RX_SOLIDS || !rx_solid_body_in(i, b); }
/* somebody else's Vita saw them hit us: what that gave our body goes where the collisions of this step go */
int rx_session_solid_hit(struct rx_session* s, const float dv[3], const float dw[3]) {
    if (!session_ok(s)) return 1; const rx_addr p = local_player(), V = p ? U32(p, 0x1ac) : 0; if (!V || !U32(V, 0x17c)) return 1; rx_addr phys_body_record(rx_addr h); const rx_addr A = phys_body_record(U32(V, 0x17c));
    for (uint32_t j = 0; j < 3; j++) SF32(A, 0x80 + 4 * j, F32(A, 0x80 + 4 * j) + dv[j]), SF32(A, 0x90 + 4 * j, F32(A, 0x90 + 4 * j) + dw[j]); return 0;
}
int rx_session_bump(struct rx_session* s, const float dv[3], int32_t crash) {""")
