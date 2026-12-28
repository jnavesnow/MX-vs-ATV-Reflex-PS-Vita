/* ---- The other players are solid: the original's own collision of two vehicles (solid.py), in our own core, for our own vehicle. Each Vita does so for its own; what a hit gives the
 * other goes to theirs, whose picture of it is up to a quarter of a second different and may not show the hit at all. The game's thread, before every step. ---- */
typedef struct { __typeof__(rx_session_solids)* solids; __typeof__(rx_session_body)* body; __typeof__(rx_session_solid_body)* parts; __typeof__(rx_session_solid_like)* like; __typeof__(rx_session_solid_hit)* hit; __typeof__(rx_session_bike_pose)* pose; } solid_core;
#define KICK 0.94f /* a step: how fast what we have just given them is forgotten; their own Vita says it by then */
static struct { float vel[3], kick[6], sum[6]; int like, was; uint32_t off, met, tell, said; } g_solid[2][NET_RIDERS - 1]; static int g_solid_told[2], g_solid_steps, g_solid_hits;
static void solids_step(const solid_core* c, struct rx_session* s, int in_lot, uint32_t tick) {
    if (!g_online) return; static rx_solid_body b; if (!g_solid_told[in_lot]) { static float m[96][16]; float at[13]; g_solid_told[in_lot] = 1; if (c->parts(s, &b) || c->body(s, at, NULL) || c->pose(s, m[0], 96) < 1) say("contact: our vehicle's body cannot be told"); else net_body(&b, at, m[0]), say("contact: our body has %d parts, %.1f heavy", (int)b.n, b.mass); }
    float me[13]; int32_t solid = 0; if (c->body(s, me, &solid)) return; net_solid(solid);
    rx_solid now[RX_SOLIDS], got[RX_SOLIDS]; memset(now, 0, sizeof now); if (c->solids(s, NULL, got)) return;
    for (int i = 0; i < NET_RIDERS - 1; i++) {
        __typeof__(&g_solid[0][0]) v = &g_solid[in_lot][i]; float d[6];
        if (!v->like && net_body_of(i, &b)) { v->like = 1; if (c->like(s, i, &b)) say("contact: no memory for rider %d's body", i); else say("contact: rider %d's body has %d parts, %.1f heavy", i, (int)b.n, b.mass); }
        if (net_was_hit(i, d) && g_set.rider_contact && tick >= v->met) { c->hit(s, d, d + 3); say("contact: rider %d hit us: %.1f %.1f %.1f ft/s, spin %.1f %.1f %.1f", i, d[0], d[1], d[2], d[3], d[4], d[5]); }
        if (got[i].hits) { for (int j = 0; j < 3; j++) v->kick[j] += got[i].dv[j], v->sum[j] += got[i].dv[j], v->kick[3 + j] += got[i].dw[j], v->sum[3 + j] += got[i].dw[j]; v->met = tick + 45; g_solid_hits++; }
        if (tick >= v->tell) { float l = 0; for (int j = 0; j < 6; j++) l += v->sum[j] * v->sum[j]; if (l > 0.01f) { net_hit(i, v->sum); if (tick >= v->said) v->said = tick + 30, say("contact: we touch rider %d, giving them %.1f %.1f %.1f ft/s, spin %.1f %.1f %.1f", i, v->sum[0], v->sum[1], v->sum[2], v->sum[3], v->sum[4], v->sum[5]); memset(v->sum, 0, sizeof v->sum); v->tell = tick + 6; } }
        rx_solid* o = &now[i]; if (!g_set.rider_contact || !net_at(i, in_lot, o->at, o->turn, o->vel, o->spin)) { v->was = 0; continue; }
        float jump = 0; for (int j = 0; j < 3; j++) { const float a = o->vel[j] - v->vel[j]; jump += a * a; v->vel[j] = o->vel[j]; } if (v->was && jump > 3600) v->off = tick + 60; v->was = 1; /* put back on the track, not ridden there: nothing to run into for a moment */
        if (tick < v->off) continue; o->on = 1; for (int j = 0; j < 3; j++) { o->at[j] -= o->vel[j] / 60; /* our body is one step behind our picture, and so is theirs */ o->vel[j] += v->kick[j]; o->spin[j] += v->kick[3 + j]; } for (int j = 0; j < 6; j++) v->kick[j] *= KICK;
    }
    c->solids(s, now, NULL); g_solid_steps++;
}
/* where the drawing side shows them, for the tests: how far from us, and whether we lie down */
static void solids_seen(const shot* o, uint32_t tick) {
    static int was; if (o->wrecked && !was) say("contact: we are down, tick %u", (unsigned)tick); was = o->wrecked;
    if (g_chase && o->nb && tick % 20 == 0) for (int i = 0; i < A.n; i++) { const float *a = o->bike[0], *b = A.v[i].bike; float f[2]; if (b[13] > 1e8f) continue; ai_level(a, f); say("ram: tick %u, %.1f ahead, %.1f aside, %.1f up; %.0f ft/s", (unsigned)tick, (b[12] - a[12]) * f[0] + (b[14] - a[14]) * f[1], (b[12] - a[12]) * f[1] - (b[14] - a[14]) * f[0], b[13] - a[13], o->b.speed); }
}
