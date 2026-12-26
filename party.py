#!/usr/bin/env python3
"""Tag, Snake and Infection between several Vitas: each core rides its own player only, the referee (net/party.c) decides the rounds. After challenge.py. See compat/rx_vita_party.h."""
import pathlib, sys
gen = pathlib.Path(sys.argv[1])
def edit(name, old, new, count=1):
    p = gen / name; s = p.read_text(encoding="utf-8", errors="surrogateescape")
    if s.count(old) != count: sys.exit(f"party: {name}: anchor found {s.count(old)} times: {old!r}")
    p.write_text(s.replace(old, new), encoding="utf-8", errors="surrogateescape")
def top(name): p = gen / name; p.write_text('#include "rx_vita_party.h"\n' + p.read_text(encoding="utf-8", errors="surrogateescape"), encoding="utf-8", errors="surrogateescape")
def end(name, code): p = gen / name; p.write_text(p.read_text(encoding="utf-8", errors="surrogateescape") + code, encoding="utf-8", errors="surrogateescape")
# ---- Tag ----
T = "game/race_tag.c"; top(T)
edit(T, "const int32_t riders = I32(act, 0x280) + I32(act, 0x26c);", "const int32_t riders = I32(act, 0x280) + I32(act, 0x26c) + rx_party.others;")
edit(T, "        act_unreached(0x0057012a, \"ONLINE: the networked tag round end\");\n    }\n", """        act_unreached(0x0057012a, "ONLINE: the networked tag round end");
    }
    if (rx_party.mode) {
        if (rx_party.end) {
            const rx_addr own = U32(U32(act, 0x268), 0);
            rx_party.end = 0;
            if (rx_party.won) SU32(own, 0xf1c, U32(own, 0xf1c) + 1);
            SU32(act, 0xff398, rx_party.won ? own : 0);
            SU32(act, 0xff394, rx_party.over != 0);
            ACT_CALL(2, rx_activity_set_state(act, 3));
        }
        ACT_END(F);
        return;
    }
""")
edit(T, "ACT_CALL(2, tag_player_wins(U32(act, 0x290), act, U32(act, 0xff398), F + 0x114, 1));", "if (U32(act, 0xff398) != 0) ACT_CALL(2, tag_player_wins(U32(act, 0x290), act, U32(act, 0xff398), F + 0x114, 1));")
edit(T, "    if (holder != 0) {\n        const float left = F32(act, 0xff38c) - F32(holder, 0xf14);", "    if (rx_party.mode ? rx_party.holder != 0 : holder != 0) {\n        const float left = rx_party.mode ? rx_party.left : F32(act, 0xff38c) - F32(holder, 0xf14);")
edit(T, "    if (U32(act, 0xff078) != 0) {\n        SU32(0, 0x009c5198, 0x41f00000u);", "    if (U32(act, 0xff078) != 0 || (rx_party.mode && !rx_party.run)) {\n        SU32(0, 0x009c5198, 0x41f00000u);")
end(T, r"""
rx_vita_party_t rx_party;
/* before a step of a round: the ball where the referee has it */
void rx_vita_tag_step(rx_addr act) {
    if (I32(act, 0x26c) < 1 || U32(act, 0x21c) != 2 || BALL(act) == 0) return;
    ACT_FRAME(F, 0xc0, 3);
    const rx_addr own = U32(U32(act, 0x268), 0);
    for (uint32_t k = 0; k < 0x80; k += 4) SU32(F + 0x40, k, 0); /* a driver without a player: another Vita's */
    for (int k = 0; k < 4; k++) if (rx_party.raise >> k & 1) ACT_CALL(4, rx_event_activity_driver(U32(act, 0x290), k & 1 ? 0x00942250u /* "BallDropped" */ : 0x00942244u /* "BallGrabbed" */, act, k < 2 ? own : F + 0x40));
    rx_party.raise = 0;
    if (U32(act, 0xff078) != 0 && rx_party.holder != 1) { /* somebody else decided otherwise */
        rx_addr r;
        ACT_CALLR(r, 1, rx_tag_driver_rule(own));
        SU32(r, 0xc, 0);
        SU32(act, 0xff078, 0);
    }
    if (U32(act, 0xff078) == 0) {
        for (int i = 0; i < 3; i++) { SF32(F + 0x10, 4u * (uint32_t)i, rx_party.ball[i]); SF32(F + 0x20, 4u * (uint32_t)i, rx_party.push[i]); }
        SF32(F, 0x1c, 0.0f); SF32(F, 0x2c, 0.0f);
        const uint32_t a[2] = {F + 0x10, 0x00d61640};
        if (rx_party.place || !rx_party.run) {
            if (U32(act, 0xff388) != 0) ACT_CALL(2, rx_tag_ball_physics(act, 0));
            (void)act_vcall(BALL(act), 0x70, 2, a);
        }
        if (rx_party.run && U32(act, 0xff388) == 0) ACT_CALL(2, rx_tag_ball_physics(act, 1));
        if (rx_party.place) ACT_CALL(2, rx_tag_ball_impulse(act, F + 0x20));
        rx_party.place = 0;
    }
    ACT_END(F);
}
void rx_vita_tag_read(rx_addr act, rx_vita_party_state* o) {
    if (BALL(act) == 0) return;
    ACT_FRAME(F, 0x20, 1);
    const uint32_t a[1] = {F + 0x10};
    (void)act_vcall(BALL(act), 0x44, 1, a);
    for (int i = 0; i < 3; i++) o->ball[i] = F32(F + 0x10, 4u * (uint32_t)i);
    ACT_END(F);
}
""")
R = "game/race_tag_driver.c"; top(R)
edit(R, "if (F32(driver, 0x130) > F32(rule, 0x10)) {", "if (rx_party.mode || F32(driver, 0x130) > F32(rule, 0x10)) {")
edit(R, "if (F32(0, 0x009e38e8 + 4 * U32(veh, 0x194)) > d2) {", "if (rx_party.mode ? rx_party.holder == 1 : F32(0, 0x009e38e8 + 4 * U32(veh, 0x194)) > d2) {")
edit(R, "ACT_CALL(2, rx_tag_ball_impulse(act, F + 0x20));\n                SU32(act, 0xff078, 0);", "ACT_CALL(2, rx_tag_ball_impulse(act, F + 0x20));\n                if (rx_party.mode) { rx_party.dropped = 1; rx_party.holder = 0; for (uint32_t k = 0; k < 3; k++) rx_party.gave[k] = F32(F + 0x20, 4 * k); }\n                SU32(act, 0xff078, 0);")
def round_end(name, won, round_, over, winner): return f"""    if (rx_party.mode) {{
        if (rx_party.end) {{
            const rx_addr own = U32(U32(act, 0x268), 0);
            rx_party.end = 0;
            SU32(act, {round_}, U32(act, {round_}) + 1);
            if (rx_party.won) SU32(own, {won}, U32(own, {won}) + 1);
            SU32(act, {winner}, rx_party.won ? own : 0);
            SU32(act, {over}, rx_party.over != 0);
            ACT_CALL(2, rx_activity_set_state(act, 3));
        }}
        ACT_END(F);
        return;
    }}
"""
BOUNDS = r"""
static void bounds_read(rx_addr act, rx_addr d, rx_vita_party_state* o, uint32_t radius, uint32_t centre, rx_addr wall) {
    rx_addr rule = 0;
    ACT_CALLR(rule, 1, rx_driver_rule_kind9(d));
    if (rule != 0 && U32(rule, 0x50) == 0) { o->bounds = F32(rule, 0x54) - F32(d, 0x130); if (!(o->bounds > 0)) o->bounds = 0.001f; }
    o->radius = F32(act, radius); o->centre[0] = F32(act, centre); o->centre[1] = F32(wall, 0xb4); o->centre[2] = F32(act, centre + 8); o->half = F32(wall, 0x11c);
}
"""
# ---- Infection ----
I = "game/race_infection.c"; top(I)
edit(I, "    const int32_t riders = I32(act, 0x26c);\n", "    const int32_t riders = I32(act, 0x26c) + rx_party.others;\n")
edit(I, "        SU8(U32(U32(act, 0x268), 4u * (uint32_t)(r % n)), 0xf14, 1); }", "        if (!rx_party.mode || rx_party.first) SU8(U32(U32(act, 0x268), 4u * (uint32_t)(r % n)), 0xf14, 1); }")
edit(I, "rx_divs(100.0f, (float)(I32(act, 0x26c) - 1))", "rx_divs(100.0f, (float)(I32(act, 0x26c) + rx_party.others > 1 ? I32(act, 0x26c) + rx_party.others - 1 : 1))")
edit(I, "    rx_set_sp(F - 8);   /* push ebp / edi */\n", round_end(I, "0xf18", "0xff080", "0xff088", "0xff08c") + "    rx_set_sp(F - 8);   /* push ebp / edi */\n")
edit(I, "ACT_CALL(1, rx_party_player_wins(U32(act, 0x290), U32(act, 0xff08c), F + 0x110, act));", "if (!rx_party.mode || U32(act, 0xff08c) != 0) ACT_CALL(1, rx_party_player_wins(U32(act, 0x290), U32(act, 0xff08c), F + 0x110, act));")
end(I, BOUNDS + r"""
void rx_vita_infection_step(rx_addr act) {
    ACT_FRAME(F, 0x80, 1);
    const rx_addr own = U32(U32(act, 0x268), 0);
    if (rx_party.sick && U32(act, 0x21c) == 2 && U8(own, 0xf14) == 0) { SU8(own, 0xf14, 1); ACT_CALL(1, rx_event_activity_driver(U32(act, 0x290), STR_INFECTED, act, own)); }
    if (rx_party.raise & 16) { for (uint32_t k = 0; k < 0x80; k += 4) SU32(F, k, 0); ACT_CALL(1, rx_event_activity_driver(U32(act, 0x290), STR_INFECTED, act, F)); }
    rx_party.raise = 0;
    ACT_END(F);
}
void rx_vita_infection_read(rx_addr act, rx_addr d, rx_vita_party_state* o) {
    o->outside = U8(d, 0xf14) != 0 && !rx_party.first && U32(act, 0x21c) == 2;
    bounds_read(act, d, o, 0xff098, 0xff0a0, WALL(act));
}
""")
# ---- Snake ----
K = "game/race_snake.c"; top(K)
edit(K, "I32(act, 0x280) + I32(act, 0x26c);", "I32(act, 0x280) + I32(act, 0x26c) + rx_party.others;")
edit(K, "    rx_set_sp(F - 8);   /* push ebx / edi */\n", round_end(K, "0xf24", "0xff09c", "0xff0a4", "0xff0a8") + "    rx_set_sp(F - 8);   /* push ebx / edi */\n")
edit(K, "ACT_CALL(2, snake_player_wins(U32(act, 0x290), act, U32(act, 0xff0a8), F + 0x110, 1));", "if (U32(act, 0xff0a8) != 0) ACT_CALL(2, snake_player_wins(U32(act, 0x290), act, U32(act, 0xff0a8), F + 0x110, 1));")
end(K, BOUNDS + r"""
void rx_vita_snake_read(rx_addr act, rx_addr d, rx_vita_party_state* o) {
    o->outside = U8(d, 0xf1c) != 0 && U32(act, 0x21c) == 2;
    o->energy = F32(d, 0xf34) / 100.0f;
    bounds_read(act, d, o, 0xff0dc, 0xff0e0, WALL(act));
}
""")
D = "game/race_snake_driver.c"; top(D)
edit(D, "const uint32_t index = U32(d, 0x148) % 0xc;", "const uint32_t index = rx_party.mode ? (uint32_t)rx_party.slot : U32(d, 0x148) % 0xc;")
edit(D, "        const rx_addr owner = U32(U32(U32(d, 0xf10), 0x268), 4 * idx);\n", "        const rx_addr owner = U32(U32(U32(d, 0xf10), 0x268), 4 * idx);\n        rx_party.killer = owner_id >= 100u && owner_id < 104u ? (int)owner_id - 100 : -1;\n")
end(D, r"""
/* the others' trails: the original's own, laid where the network has their riders */
void rx_vita_snake_step(rx_addr act) {
    static rx_addr trail[4]; static int had[4]; static unsigned tick; static float was[4][3];
    ACT_FRAME(F, 0x100, 2);
    const rx_addr own = U32(U32(act, 0x268), 0);
    if (rx_party.raise & 16) { for (uint32_t k = 0; k < 0x80; k += 4) SU32(F, k, 0); ACT_CALL(1, snake_eliminated(U32(act, 0x290), act, F, F)); }
    rx_party.raise = 0;
    if (U32(act, 0x21c) != 2) rx_party.killer = -1;
    tick++;
    for (int k = 0; k < 4; k++) {
        if (k == rx_party.slot) continue;
        const int on = rx_party.snake[k].on && U32(act, 0x21c) >= 2;
        if (on && trail[k] == 0) {
            rx_addr p;
            ACT_CALLR(p, 1, rx_reflex_aligned_alloc(0x150));
            if (p != 0) ACT_CALLR(trail[k], 3, rx_snake_trail_construct(p, U32(U32(act, 0x234), 0x20138), 0x009ca020 + ((uint32_t)k << 4), 100u + (uint32_t)k, act + 0xff070));
        }
        if (trail[k] == 0) continue;
        if (!on) { if (had[k]) ACT_CALL(0, rx_snake_trail_reset(trail[k])); had[k] = 0; continue; }
        if ((tick + (unsigned)k) & 1) continue; /* every other step each */
        const float *at = rx_party.snake[k].at, *up = rx_party.snake[k].up;
        const float x = at[0] - was[k][0], y = at[1] - was[k][1], z = at[2] - was[k][2];
        if (had[k] && x * x + y * y + z * z > 60 * 60) ACT_CALL(0, rx_snake_trail_new_chain(trail[k])); /* put somewhere else */
        had[k] = 1;
        for (uint32_t c = 0; c < 0x40; c += 4) SU32(F + 0x80, c, 0);
        for (uint32_t c = 0; c < 3; c++) { was[k][c] = at[c]; SF32(F + 0x80, 0x10 + 4 * c, up[c]); SF32(F + 0x80, 0x30 + 4 * c, at[c]); }
        const float w = rx_party.snake[k].wide ? 12.0f : 6.0f;
        ACT_CALL(4, rx_snake_trail_update(F + 0x80, trail[k], w, w, w));
    }
    (void)own;
    ACT_END(F);
}
""")
W = "game/race_snake_trail.c"; top(W)
edit(W, "static void vtx(rx_addr d, rx_addr s, float w, int cap) {\n", "static void vtx(rx_addr d, rx_addr s, float w, int cap) {\n    return; /* drawn from rx_vita_trails */\n")
edit(W, "ACT_CALLR(v, 1, rx_reflex_aligned_alloc(3u * RING * 0x28u));", "ACT_CALLR(v, 1, rx_reflex_aligned_alloc(64));")
edit(W, "static void cap_points(rx_addr shape, rx_addr s, rx_addr buf, float v, const float n[3]) {\n", "static void cap_points(rx_addr shape, rx_addr s, rx_addr buf, float v, const float n[3]) {\n    return;\n")
edit(W, "rx_gpu_create_vb(0xea600, 0, VB_TABLE + 8 * i, ", "rx_gpu_create_vb(0x100, 0, VB_TABLE + 8 * i, ")
edit(W, "rx_gpu_create_vb(0xea600, 0, VB_TABLE + 8 * i + 4, ", "rx_gpu_create_vb(0x100, 0, VB_TABLE + 8 * i + 4, ")
edit(W, "    SU32(obj, 0x100, SHAPE);\n    ACT_CALL(0, (void)rx_snake_segment_pool_init(obj + 0x108));", "    SU32(obj, 0x100, SHAPE);\n    { uint32_t c = 0xd8000000u; for (uint32_t k = 0; k < 3; k++) { const float x = F32(color, 4 * k); c |= (uint32_t)(255.0f * (x > 1 ? 1 : x > 0 ? x : 0)) << 8 * k; } trail_of(obj)->colour = c; }\n    ACT_CALL(0, (void)rx_snake_segment_pool_init(obj + 0x108));")
edit(W, "/* a pool {+0 the block, +4 n, the free list}", r"""rx_vita_trail rx_vita_trails[4];
static rx_vita_trail* trail_of(rx_addr t) { const uint32_t id = U32(t, 0x104); return &rx_vita_trails[(id >= 100u ? id - 100u : (uint32_t)rx_party.slot) & 3u]; }
static void trail_put(rx_vita_trail* o, uint32_t n, rx_addr s, int first) {
    const uint32_t k = n % TRAIL_ROOM; const float w = F32(s, 0x40) * 0.1f, h = F32(s, 0x44);
    for (int c = 0; c < 3; c++) o->at[k][c] = F32(s, 0x10 + 4u * (uint32_t)c);
    o->first[k] = (uint8_t)first; if (o->v == NULL) return;
    for (int i = 0; i < 4; i++) {
        rx_vita_corner* q = &o->v[4 * k + (uint32_t)i]; const float x = i < 2 ? -w : w, y = i == 1 || i == 2 ? h : 0;
        for (uint32_t c = 0; c < 3; c++) q->p[c] = F32(s, 0x10 + 4 * c) + F32(s, 0x20 + 4 * c) * x + F32(s, 0x30 + 4 * c) * y;
        q->c = y > 0 ? o->colour : (o->colour & 0xff000000u) | (o->colour >> 1 & 0x7f7f7fu);
    }
}
/* a pool {+0 the block, +4 n, the free list}""")
edit(W, "    const rx_addr prev = U32(s, 4);\n    if (prev == 0) { ACT_END(F); return; }\n", "    const rx_addr prev = U32(s, 4);\n    { rx_vita_trail* o = trail_of(t); if (prev != 0 && U32(prev, 4) == 0) trail_put(o, o->head - 1, prev, 1); trail_put(o, o->head, s, prev == 0); o->head++; }\n    if (prev == 0) { ACT_END(F); return; }\n")
edit(W, "        pool_put(t + 0x108, seg);\n", "        pool_put(t + 0x108, seg);\n        trail_of(t)->tail++;\n")
edit(W, "    pool_put(t + 0x108, last);\n", "    pool_put(t + 0x108, last);\n    trail_of(t)->head--;\n")
# every Vita's own player is the list's first: its place on the circle is its gate
Z = "game/build_activity_driver.c"; top(Z)
edit(Z, "        SU32(P, 0x1fc, act_cell(t, 0x0093df18, r));   /* \"Team\" */\n        break;\n    }\n", "        SU32(P, 0x1fc, act_cell(t, 0x0093df18, r));   /* \"Team\" */\n        break;\n    }\n    if (rx_party.mode) SU32(P, 0x1dc, (uint32_t)rx_party.slot);\n")
# ---- the session's side ----
S = "api/race_format_session.inc"; p = gen / S
p.write_text('#include "rx_vita_party.h"\n' + p.read_text() + r'''
void rx_vita_tag_step(rx_addr act); void rx_vita_tag_read(rx_addr act, rx_vita_party_state* o);
void rx_vita_infection_step(rx_addr act); void rx_vita_infection_read(rx_addr act, rx_addr d, rx_vita_party_state* o); void rx_vita_snake_step(rx_addr act); void rx_vita_snake_read(rx_addr act, rx_addr d, rx_vita_party_state* o);
static rx_addr party_activity(struct rx_session* s) {
    if (!session_ok(s) || !rx_party.mode) return 0;
    const rx_addr player = local_player(), act = player ? U32(player, 0x94) : 0;
    return act && I32(act, 0x26c) > 0 ? act : 0;
}
void rx_vita_party_step(struct rx_session* s) {
    const rx_addr act = party_activity(s); if (!act) return;
    if (rx_party.mode == 1) rx_vita_tag_step(act); else if (rx_party.mode == 2) rx_vita_snake_step(act); else rx_vita_infection_step(act);
}
int rx_vita_party_read(struct rx_session* s, rx_vita_party_state* o) {
    memset(o, 0, sizeof *o); const rx_addr act = party_activity(s); if (!act) return 0;
    const rx_addr d = U32(U32(act, 0x268), 0), veh = U32(U32(d, 0x74), 0x1ac);
    o->state = (int)U32(act, 0x21c); o->wrecked = U32(veh, 0x280) != 0;
    for (uint32_t k = 0; k < 3; k++) o->at[k] = F32(veh, 0xc0 + 4 * k);
    if (rx_party.mode == 1) { o->reach = F32(0, 0x009e38e8 + 4 * U32(veh, 0x194)); o->wrecked |= U32(d, 0xf24) != 0; rx_vita_tag_read(act, o); }
    else if (rx_party.mode == 2) rx_vita_snake_read(act, d, o); else rx_vita_infection_read(act, d, o);
    return 1;
}
''')
print("party: ok")
