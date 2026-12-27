#!/usr/bin/env python3
"""Stages of the Reflex frame that can be switched off (rx_trim bits), applied to the generated sources after
compat/patch_sources.py and speedups.py. rx_trim counts from the start of a race on (its finish too: tools/finish.sh shows the same cameras and results), rx_trim_early before it.
1 render sync, 2 bone sampling, 4 the scene ticker, 8 the renderer's side of the frame,
16 the walking background figures and animals (they look at the riders, nothing looks at them; not drawn),
32 for rx_trim_early: in the ticker, the scenery's looping animations and the start line's extras (cameras, riders and the ride stay the same: tools/intro.sh)."""
import pathlib, sys
gen = pathlib.Path(sys.argv[1])
def edit(name, old, new):
    p = gen / name
    s = p.read_text()
    if s.count(old) != 1:
        sys.exit(f"trim: {name}: anchor found {s.count(old)} times: {old!r}")
    p.write_text(s.replace(old, new))
edit("game/loop_engine.c", "void rx_render_sync_data(rx_addr c, uint32_t frame) {\n",
     "int rx_trim, rx_trim_early, rx_trim_now;\nvoid rx_render_sync_data(rx_addr c, uint32_t frame) {\n    if (rx_trim_now & 1) return;\n")
edit("game/loop_engine.c", "void rx_scene_ticker_run(rx_addr scene) {\n",
     "extern int rx_trim_now;\nvoid rx_scene_ticker_run(rx_addr scene) {\n"
     "    const int few = rx_trim_now & 4; /* only the prop with a particle emitter (Renne's): it draws from the same random numbers as the riding */\n"
     "    const int early = rx_trim_now & 32;\n")
edit("game/loop_engine.c", "        const rx_addr e = U32(U32(scene, 0x2c90), 4u * (uint32_t)i);\n        float d = now",
     "        const rx_addr e = U32(U32(scene, 0x2c90), 4u * (uint32_t)i);\n        if (few && loop_vslot(e, 0x4c) != 0x006ba520) continue;\n"
     "        if (early) { const uint32_t f = loop_vslot(e, 0x4c); if (f == 0x006ba250 || f == 0x006bb340 || f == 0x0074ab50 || f == 0x004137b0) continue; }\n        float d = now")
edit("api/rx_session.c", "    frame_render_run(c);\n    /* RENDER BOUNDARY",
     "    extern int rx_trim_now;\n    if (!(rx_trim_now & 8)) frame_render_run(c);\n    /* RENDER BOUNDARY")
edit("api/rx_session.c", "    s->last_dt = dt;\n",
     "    s->last_dt = dt;\n    {\n        extern int rx_trim, rx_trim_early, rx_trim_now, rx_anim_skip;\n"
     "        rx_trim_now = s->state == RX_SESSION_RACING || s->state == RX_SESSION_FINISHED ? rx_trim : s->state == RX_SESSION_COUNTDOWN ? rx_trim_early : s->state == RX_SESSION_LOADING && (rx_trim_early & 64) ? rx_trim_early : 0;\n    }\n")
edit("api/rx_session.c", "s->state == RX_SESSION_RACING && rx_step_unseen;\n",
     "s->state == RX_SESSION_RACING && rx_step_unseen;\n        { extern int rx_trim_now; if (rx_trim_now & 2) rx_anim_skip = 1; }\n")
edit("game/loop_entity.c", "void rx_land_animal_update(rx_addr e, float dt) {\n",
     "void rx_land_animal_update(rx_addr e, float dt) {\n    extern int rx_trim_now; if (rx_trim_now & 16) return;\n")
# a gate of our own choosing: the player's start zone, which the game itself fills for a career race (each player of a multiplayer race another)
edit("game/build_activity_driver.c", "        for (int32_t k = 0x10; k < I32(A, 0x880); k++) {   /* (w-rc-core) slots 28..31 in side storage */\n",
     "        extern int rx_vita_zone;\n        for (int32_t k = 0x10 + (rx_vita_zone > 0 && rx_vita_zone < I32(A, 0x880) - 0x10 ? rx_vita_zone : 0); k < I32(A, 0x880); k++) {\n")
edit("game/build_activity_driver.c", "        int32_t k = I32(p, 0x1dc);\n        if (k == -1) {\n",
     "        int32_t k = I32(p, 0x1dc);\n        extern int rx_vita_zone; extern int rx_vita_gate_was, rx_vita_gate_of; rx_vita_gate_was = k; rx_vita_gate_of = I32(A, 0x880); if (rx_vita_zone >= 0 && I32(A, 0x880) > 0) { /* online: side by side about the gate the game had picked, which is the same one for everybody; on a grid from its front */ const int32_t of = I32(A, 0x880); k = ((k >= 4 ? k - 2 : 0) + rx_vita_zone) % of; SU32(p, 0x1dc, (uint32_t)k); }\n        if (k == -1) {\n")
edit("game/build_activity_freeride_run.c", "            SU32(d, 0x10, U32(out, 0x20)); SU32(d, 0x14, U32(out, 0x24)); SU32(d, 0x18, U32(out, 0x28));\n            SU32(used, 4u * (uint32_t)slot, 1);\n",
     "            SU32(d, 0x10, U32(out, 0x20)); SU32(d, 0x14, U32(out, 0x24)); SU32(d, 0x18, U32(out, 0x28));\n            SU32(used, 4u * (uint32_t)slot, 1);\n            { extern float rx_vita_aside; if (rx_vita_aside != 0) { const float x = F32(d, 0x10), z = F32(d, 0x18), n = rx_vita_aside / sqrtf(x * x + z * z); SF32(d, 0, F32(d, 0) - z * n); SF32(d, 8, F32(d, 8) + x * n); } }\n")
# the ground for a renderer that keeps its own copy: no second 16 MB copy here, only the rectangle that changed since the last call
p = gen / "api/rx_session.c"
p.write_text(p.read_text() + """
int rx_vita_zone = -1, rx_vita_gate_was, rx_vita_gate_of; float rx_vita_aside; /* feet to the right of the start place: the riders on an online practice lot */ /* zone: online, which of the riders we are; -1: the gate the game gives */
int rx_vita_terrain(struct rx_session* s, rx_terrain_info* out, int32_t rect[4]) {
    if (!session_ok(s)) return 1;
    memset(out, 0, sizeof *out);
    const rx_addr t = active_terrain();
    if (!t) return 2;
    out->samples = U32(t, 0x44c0); out->stride = U32(t, 0x44bc); out->spacing = F32(t, 0x44e8);
    out->min_x = F32(t, 0x44d8); out->min_z = F32(t, 0x44dc); out->max_x = F32(t, 0x44e0); out->max_z = F32(t, 0x44e4); out->gain = F32(t, 0xbc);
    if (!out->samples || !out->stride) return 2;
    uint32_t pitch = 0; const rx_addr bits = terrain_deform_bits(t, &pitch);
    rect[0] = rect[1] = 0; rect[2] = rect[3] = (int32_t)out->samples;
    if (!bits) rect[2] = rect[3] = 0; else (void)rx_d3d_track_take(bits, rect);
    return 0;
}
/* where the start gate is (its entity's matrix at +0x30); 0: this event has none */
int rx_vita_gate(struct rx_session* s, float out[16]) {
    static rx_addr scene, gate; if (!session_ok(s)) return 0;
    const rx_addr now = scene_manager(); if (!now) return 0;
    if (now != scene) { scene = now; gate = 0; const int32_t n = scene_entities(s); for (int32_t i = 0; i < n && !gate; i++) if (U32(s->scene_entities[i], 0) == 0x0095fc24u) gate = s->scene_entities[i]; }
    if (!gate) return 0;
    copy_floats(out, gate + 0x30, 16); return 1;
}
""")
