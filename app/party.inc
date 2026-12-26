/* ---- Tag, Snake and Infection: between the core, the referee (net/party.c) and the picture ---- */
#include "../net/party_ride.h"
#define HEAD_BONE 31
static struct { int mode; volatile int over; char name[PARTY_RIDERS][32]; float at[PARTY_RIDERS][3]; int here; } g_party; /* at: where each is drawn */
static int party(void) { static int m = -1; if (m < 0) m = party_kind(g_choice.ev.activity); return m; }
/* which of a Free Ride pack's own things stand there: pack_prop.gate */
static int pack_part(void) { return party() == PARTY_TAG ? 4 : party() ? 5 : ride_part(); }
static void party_open(void) { if (!party()) return; const int target = party() == PARTY_INFECTION ? 4 : g_choice.ev.duration; party_ride_begin(party(), net_slot(), g_online ? g_online : 1); net_party(party(), target); say("mini game %d, to %d, gate %d of %d", party(), target, net_slot(), g_online); }
static void party_after(struct rx_session* s, float dt) {
    if (!party()) return; const int h = R_.holder, e = R_.done, st = R_.c.state, r = R_.referee, o = R_.s.out; party_ride_step(s, dt, net_party_step);
    if (h != R_.holder) say("ball: gate %d has it", R_.holder == PARTY_NOBODY ? -1 : R_.holder); if (o != R_.s.out) say("out: %d", R_.s.out); if (st != R_.c.state || e != R_.done || r != R_.referee) say("round %d, state %d, referee %d; %d ended, won by %d, over %d; wins %d %d %d %d", R_.done, R_.c.state, R_.referee, R_.s.ended, R_.s.winner, R_.s.over, R_.s.row[0].wins, R_.s.row[1].wins, R_.s.row[2].wins, R_.s.row[3].wins);
}
/* testing (script key G): after the ball or whoever has it; away with it; else round and round */
static int party_ride_self(struct rx_session* s, rx_pad* pad, int tick) {
    if (!party()) return 0; static float at[96 * 16], was[2]; static int resetting; static int16_t steer; static uint8_t gas = 255;
    if (tick % 4 == 0 && rx_session_bike_pose(s, at, 96) > 0) {
        float dx = R_.s.ball[0] - at[12], dz = R_.s.ball[2] - at[14]; if (rx_party.holder == 1 || party() != PARTY_TAG) { const float x = at[12] - R_.c.centre[0], z = at[14] - R_.c.centre[2]; if (party() == PARTY_TAG) dx = at[8], dz = at[10]; else { const float r = sqrtf(x * x + z * z) + 1, in = (r - R_.c.radius * 0.4f) / 100; dx = -z / r - x / r * in; dz = x / r - z / r * in; } }
        const float turn = atan2f(dx * at[0] + dz * at[2], dx * at[8] + dz * at[10]), x = turn * 45000; steer = x > 32000 ? 32000 : x < -32000 ? -32000 : x; gas = fabsf(turn) < 0.4f ? 230 : 110;
        if (tick % 360 == 0) { const float ex = at[12] - was[0], ez = at[14] - was[1]; if (R_.c.state == 2 && ex * ex + ez * ez < 64) resetting = 30; was[0] = at[12]; was[1] = at[14]; }
    }
    pad->lx = steer; pad->right_trigger = gas; if (resetting) resetting--, pad->buttons |= 0x20; return 1;
}
/* ---- the drawing side ---- */
static const char* party_name(int slot) { return slot >= 0 && slot < PARTY_RIDERS && g_party.name[slot][0] ? g_party.name[slot] : "Player"; }
static void party_who(const shot* o) { /* who is where, once a picture */
    if (!party()) return; const int me = net_slot(); g_party.here = 1 << me; snprintf(g_party.name[me], 32, "%s", net_name()); memcpy(g_party.at[me], o->bike[0] + 12, 12);
    for (int i = 0; i < A.n; i++) { net_rider r; if (!net_rider_at(N.who[i], &r) || r.slot < 0 || r.slot >= PARTY_RIDERS) continue; snprintf(g_party.name[r.slot], 32, "%s", r.name); if (r.gone || A.v[i].bike[13] > 1e8f) continue; memcpy(g_party.at[r.slot], A.v[i].bike + 12, 12); g_party.here |= 1 << r.slot; }
}
static rival* party_rider(int slot) { for (int i = 0; i < A.n; i++) { net_rider r; if (net_rider_at(N.who[i], &r) && r.slot == slot) return &A.v[i]; } return NULL; }
/* the ball on another's head: where the original has it on ours (tools/party.c with HEAD=1 measured it) */
static void party_props(shot* o) {
    if (party() != PARTY_TAG) return; const int h = R_.holder; if (h == PARTY_NOBODY || h == net_slot()) return; const rival* v = party_rider(h); if (!v || !v->shown) return;
    for (int i = 0; i < o->nl; i++) if (g_prop[o->live[i].prop].gate == PART_FREE + 4) { const float* b = v->mr[HEAD_BONE]; float* m = o->live[i].m; if (!b[12] && !b[14]) return; for (int j = 0; j < 3; j++) m[j] = -b[4 + j], m[4 + j] = b[j], m[8 + j] = b[8 + j], m[12 + j] = b[12 + j] + 1.55f * b[j] - 0.25f * b[4 + j]; o->live[i].shown = 1; }
}
static void party_hud(const shot* o, ui_hud* h) {
    if (!party() || !h->valid) return; static party_state s; net_party_look(&s); uint8_t in[PARTY_RIDERS]; const int me = net_slot(), n = party_order(&s, in), live = R_.c.state == 2 && s.judged == (uint8_t)(R_.done + 1); h->party = party(); h->riders = n > 1 ? n : 1; h->place = 1; h->num_laps = 0;
    for (int i = 0; i < n; i++) { if (in[i] == me) h->place = i + 1; if (i < 3) snprintf(h->top[i], sizeof h->top[i], "%d %.24s", i + 1, party_name(in[i])); }
    h->round = R_.done + 1; h->win_events = R_.done; if (R_.done && s.ended) { h->win_who = s.winner == PARTY_NOBODY ? -1 : s.winner == me; h->win_match = s.over; snprintf(h->win_name, sizeof h->win_name, "%.31s", s.winner == PARTY_NOBODY ? "" : party_name(s.winner)); }
    h->held = live ? s.row[me].time : 0; h->it = !live ? 0 : s.holder == PARTY_NOBODY ? 1 : 2; if (live && s.holder != PARTY_NOBODY) snprintf(h->it_name, sizeof h->it_name, "%.31s", party_name(s.holder)); h->outside = live && R_.c.bounds > 0 ? R_.c.bounds : 0; h->energy = live ? R_.c.energy : 1;
    static int was, round = -1, last = -1; if (round != s.judged) round = s.judged, was = party() == PARTY_INFECTION ? 0 : s.out; const int fresh = live ? s.out & ~was : 0; was |= fresh; static unsigned events; for (int i = 0; i < PARTY_RIDERS; i++) if (fresh >> i & 1) events++, last = i; h->cut_events = events; if (last >= 0) snprintf(h->cut_name, sizeof h->cut_name, "%.31s", party_name(last));
    const rx_camera* c = &o->cam; const float fx = c->forward[0], fz = c->forward[2], fl = sqrtf(fx * fx + fz * fz); if (fl < 1e-4f) return; const float deg = acosf(fmaxf(-1, fminf(1, fz / fl))) * 57.29578f; h->compass = 1; h->heading = fx >= 0 ? deg : 360 - deg; h->gate[0] = h->gate[1] = -1; h->marks = 0;
    for (int i = 0; i <= PARTY_RIDERS; i++) { const int ball = i == PARTY_RIDERS; if (ball ? party() != PARTY_TAG || s.holder == me : i == me || !(g_party.here >> i & 1)) continue; const float* p = !ball ? g_party.at[i] : s.holder != PARTY_NOBODY && s.holder < PARTY_RIDERS ? g_party.at[s.holder] : s.ball;
        const float dx = p[0] - c->position[0], dz = p[2] - c->position[2], d = sqrtf(dx * dx + dz * dz); float b = d > 0 ? acosf(fmaxf(-1, fminf(1, (fx * dx + fz * dz) / (fl * d)))) * 57.29578f : 0; if (b > 45) b = 45; const int k = h->marks++; h->mark[k].icon = ball ? 27 : 28 + i; h->mark[k].bearing = dx * c->right[0] + dz * c->right[2] < 0 ? -b : b; h->mark[k].alpha = 1; }
}
static void party_clock(char* o, float s) { const unsigned c = (unsigned)(s * 100 + 0.5f); snprintf(o, 16, "%02u:%02u.%02u", c / 6000 % 100, c / 100 % 60, c % 100); }
/* the match is over and its last three seconds too: the table, all of it the referee's */
static int party_results(ui_results* r) {
    static party_state s; net_party_look(&s); if (!party() || !s.over || (R_.c.state == 2 && R_.done != s.ended)) return 0; static double since; if (since) return now_ms() - since >= 3500; since = now_ms(); /* the table as the match ended: who leaves meanwhile stays in it */
    memset(r, 0, sizeof *r); r->ready = 1; r->columns = 2; strcpy(r->title[0], "STR_ACTIVITYRESULTSCOLUMN_WINS"); strcpy(r->title[1], party() == PARTY_TAG ? "STR_ACTIVITYRESULTSCOLUMN_TAGITTIME" : party() == PARTY_SNAKE ? "STR_ACTIVITYRESULTSCOLUMN_SNAKEELIMINATIONS" : "STR_ACTIVITYRESULTSCOLUMN_OUTBREAKINFECTED");
    uint8_t in[PARTY_RIDERS]; r->rows = party_order(&s, in); for (int i = 0; i < r->rows; i++) { const party_row* p = &s.row[in[i]]; r->row[i].index = i; r->row[i].local = in[i] == net_slot(); snprintf(r->row[i].name, sizeof r->row[i].name, "%s", party_name(in[i])); snprintf(r->row[i].cell[0], 16, "%d", p->wins); if (party() == PARTY_TAG) party_clock(r->row[i].cell[1], p->total); else snprintf(r->row[i].cell[1], 16, "%d", p->count); }
    return 0;
}

/* what the original draws and this port has no renderer for: the trails (the core's own segments, two faces and a top), the wall that closes in, the fire on an infected rider or the ball; all plain coloured triangles */
static pack_vert* g_trail_v[PARTY_RIDERS]; static uint16_t* g_trail_i; static pack_vert *g_wall_v[3], *g_fire_v[3]; static uint16_t *g_wall_i, *g_fire_i;
#define WALL_N 96
#define FIRE_N 16 /* puffs: seven corners each, clear at the rim */
static int party_art(void) { /* before the game's thread begins */
    if (!party()) return 1; _Static_assert(sizeof(pack_vert) == sizeof(rx_vita_corner), "corners");
    if (party() == PARTY_SNAKE) {
        for (int k = 0; k < PARTY_RIDERS; k++) { if (k < g_online && !(g_trail_v[k] = gpu(&g_ram, TRAIL_ROOM * 4 * sizeof(pack_vert)))) return 0; rx_vita_trails[k].v = (rx_vita_corner*)g_trail_v[k]; }
        uint16_t* o = g_trail_i = gpu(&g_ram, TRAIL_ROOM * 18 * 2); if (!o) return 0;
        for (int i = 0; i < TRAIL_ROOM; i++) { const int a = 4 * i, b = 4 * ((i + 1) % TRAIL_ROOM); for (int q = 0; q < 3; q++) { const int t[6] = {a + q, a + q + 1, b + q, b + q, a + q + 1, b + q + 1}; for (int k = 0; k < 6; k++) *o++ = t[k]; } }
    }
    if (party() != PARTY_TAG) { for (int k = 0; k < 3; k++) if (!(g_wall_v[k] = gpu(&g_ram, WALL_N * 3 * sizeof(pack_vert)))) return 0; uint16_t* o = g_wall_i = gpu(&g_ram, WALL_N * 12 * 2); if (!o) return 0; for (int i = 0; i < WALL_N; i++) for (int q = 0; q < 2; q++) { const int a = 3 * i + q, b = 3 * ((i + 1) % WALL_N) + q, t[6] = {a, b, a + 1, b, b + 1, a + 1}; for (int k = 0; k < 6; k++) *o++ = t[k]; } }
    for (int k = 0; k < 3; k++) if (!(g_fire_v[k] = gpu(&g_ram, PARTY_RIDERS * FIRE_N * 7 * sizeof(pack_vert)))) return 0; uint16_t* o = g_fire_i = gpu(&g_ram, PARTY_RIDERS * FIRE_N * 18 * 2); if (!o) return 0; for (int i = 0; i < PARTY_RIDERS * FIRE_N; i++) for (int k = 0; k < 6; k++) *o++ = 7 * i, *o++ = 7 * i + 1 + k, *o++ = 7 * i + 1 + (k + 1) % 6; return 1;
}
static void trails_draw(const float vp[16]) {
    const float reach = 1200;
    for (int k = 0; k < PARTY_RIDERS; k++) {
        const rx_vita_trail* t = &rx_vita_trails[k]; if (!t->v) continue; const uint32_t head = t->head, tail = t->tail; if (head - tail < 2 || head - tail > TRAIL_ROOM) continue;
        uint32_t from = tail; while (from + 1 < head) { /* in pieces of 32, not across the ring's end nor from one chain to the next */
            uint32_t to = from + 1; const uint32_t end = (from | 31) + 1; while (to < head && to < end && !t->first[to % TRAIL_ROOM]) to++; if (to < head && !t->first[to % TRAIL_ROOM]) to++; /* to: one past the last corner row */
            const float* at = t->at[from % TRAIL_ROOM]; const float x = at[0] - g_eye[0], y = at[1] - g_eye[1], z = at[2] - g_eye[2], w = vp[3] * at[0] + vp[7] * at[1] + vp[11] * at[2] + vp[15];
            if (to - from > 1 && w > -200 && x * x + y * y + z * z < reach * reach) draw(1, vp, g_trail_v[k], g_trail_i + from % TRAIL_ROOM * 18, (to - from - 1) * 18);
            from = to < head && t->first[to % TRAIL_ROOM] ? to : to - 1;
        }
    }
}
static void wall_draw(const float vp[16]) {
    const rx_vita_party_state* c = &R_.c; if (!g_wall_i || !(c->radius > 1)) return; static float ring[WALL_N][2]; if (!ring[0][0]) for (int i = 0; i < WALL_N; i++) ring[i][0] = cosf(i * (6.2831853f / WALL_N)), ring[i][1] = sinf(i * (6.2831853f / WALL_N));
    pack_vert* v = g_wall_v[g_frame % 3]; const float r = c->radius;
    for (int i = 0; i < WALL_N; i++) { const float x = c->centre[0] + ring[i][0] * r, z = c->centre[2] + ring[i][1] * r, dx = x - g_eye[0], dz = z - g_eye[2], d = sqrtf(dx * dx + dz * dz), a = d > 900 ? 0.16f : 0.42f - 0.26f * d / 900, y = ground_at(x, z);
        for (int q = 0; q < 3; q++) { const pack_vert p = {{x, y + (q == 0 ? -30 : q == 1 ? 25 : 110), z}, {0, 0}, (uint32_t)(255 * (q == 2 ? 0 : a)) << 24 | (i & 1 ? 0x1010d0 : 0x2020ff)}; *v++ = p; } }
    draw(1, vp, g_wall_v[g_frame % 3], g_wall_i, WALL_N * 12);
}
static void fire_at(pack_vert** o, const float at[3], float size, float time, int who, const float right[3]) { /* tongues that rise, widen and go dark; nothing kept from picture to picture */
    for (int i = 0; i < FIRE_N; i++) {
        const float h = i * 0.6180340f + who * 0.37f, p = time * 1.35f + h, age = p - floorf(p), turn = (floorf(p) + i * 7) * 2.4f, s = size * (0.45f + 0.65f * age) * 0.75f, out = size * 0.35f * (0.4f + age), x = at[0] + cosf(turn) * out, y = at[1] + size * 1.9f * age, z = at[2] + sinf(turn) * out;
        const uint32_t a = 210 * (1 - age) * (age < 0.1f ? age * 10 : 1), g = age < 0.55f ? 170 - 250 * age : 32, red = age < 0.55f ? 255 : 48, b = age < 0.55f ? 30 : 34, c = a << 24 | b << 16 | g << 8 | red;
        static const float rim[7][2] = {{0, 0}, {1, 0}, {0.5f, 0.866f}, {-0.5f, 0.866f}, {-1, 0}, {-0.5f, -0.866f}, {0.5f, -0.866f}}; for (int j = 0; j < 7; j++) { const pack_vert q = {{x + right[0] * s * rim[j][0], y + s * 1.25f * rim[j][1], z + right[2] * s * rim[j][0]}, {0, 0}, j ? c & 0xffffff : c}; *(*o)++ = q; }
    }
}
static void party_draw_art(const shot* o, const float vp[16]) {
    if (!party()) return; static double t0; const double now = now_ms(); if (!t0) t0 = now; const float time = (now - t0) / 1000; sceGxmSetFragmentProgram(g_ctx, g_fshade);
    if (party() == PARTY_SNAKE) depth(SCE_GXM_DEPTH_FUNC_LESS_EQUAL, 1), trails_draw(vp);
    depth(SCE_GXM_DEPTH_FUNC_LESS_EQUAL, 0); wall_draw(vp);
    pack_vert *const v = g_fire_v[g_frame % 3], *e = v; const int out = R_.c.state == 2 ? R_.s.out : 0;
    if (party() == PARTY_INFECTION) { for (int i = 0; i < PARTY_RIDERS; i++) if ((g_party.here >> i & 1) && (i == net_slot() ? (out >> i & 1) || (rx_party.first && R_.c.state == 1) : out >> i & 1)) { const float at[3] = {g_party.at[i][0], g_party.at[i][1] + 0.5f, g_party.at[i][2]}; if (i != net_slot() || !o->inside) fire_at(&e, at, 3.2f, time, i, o->cam.right); } }
    else if (party() == PARTY_TAG) for (int i = 0; i < o->nl; i++) if (g_prop[o->live[i].prop].gate == PART_FREE + 4 && o->live[i].shown) { fire_at(&e, o->live[i].m + 12, 1.6f, time, 0, o->cam.right); break; }
    if (e > v) draw(1, vp, v, g_fire_i, (e - v) / 7 * 18); depth(SCE_GXM_DEPTH_FUNC_LESS_EQUAL, 1);
}
/* where the others lay their trails: from the picture to the core */
static void party_lay(void) {
    if (party() != PARTY_SNAKE) return; for (int i = 0; i < A.n; i++) { net_rider r; if (!net_rider_at(N.who[i], &r) || r.slot < 0 || r.slot >= PARTY_RIDERS || r.gone || A.v[i].bike[13] > 1e8f || (!A.v[i].bike[12] && !A.v[i].bike[14])) continue; const float* b = A.v[i].bike; for (int j = 0; j < 3; j++) rx_party.snake[r.slot].at[j] = b[12 + j], rx_party.snake[r.slot].up[j] = b[4 + j]; }
}
