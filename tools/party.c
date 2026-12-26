/* party <level> <Tag|Snake|Infection> <players> <rounds> [seconds] [which gate is ours]: a mini game on the Mac with the Vita's memory rules: one real core, the other riders made up, and the referee among them or not */
#include "rx_api.h"
#include "rx_heap.h"
#include "rx_vita_mem.h"
#include "rx_mem.h"
#include "../net/party_ride.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
extern int rx_trim, rx_trim_early, rx_vita_zone; int rx_session_bump(struct rx_session* s, const float dv[3], int32_t crash);
static float top(void) { uint32_t t = RX_VITA_HEAP_LO; for (int i = 0; i < rx_heap_blocks(); i++) { rx_addr a; uint32_t n; int l; rx_heap_block(i, &a, &n, &l); if (a + n > t) t = a + n; } return (t - RX_VITA_HEAP_LO) / 1048576.0f; }
static party_state J; static party_in in[4]; static int players, slot, who; static float rest[4], down[4], sim_ball[3]; static float rnd(void) { return rand() / (float)RAND_MAX; }
static int judge(const party_me* me, const float ball[3], float dt, party_state* out) {
    in[slot].here = 1; memcpy(in[slot].from, in[slot].me.at, 12); in[slot].me = *me; static int began; began |= me->playing; if (!began) { *out = J; return who == slot; }
    for (int i = 0; i < players; i++) if (i != slot) { /* the made-up ones ride straight at the ball or its holder, 30 ft/s, and fall now and then */
        party_in* p = &in[i]; p->here = 1; if (p->me.playing && p->me.done != J.ended) p->me.playing = 0, rest[i] = 9; if (!p->me.playing) { if ((rest[i] -= dt) <= 0 && !J.over) p->me.playing = 1, p->me.done = J.ended, memcpy(p->me.at, me->at, 12), p->me.at[0] += 60 + 25 * i; memcpy(p->from, p->me.at, 12); continue; }
        if (J.mode != PARTY_TAG) { static float yaw[4]; if (rnd() < 0.01f) yaw[i] += rnd() * 2 - 1; float v = 45; memcpy(p->from, p->me.at, 12);
            if (getenv("CROSS")) { static float a; a += dt * 1.6f / 1; p->me.at[0] = me->at[0] + 0; const float* m = me->at; static float c0[3]; static int set; if (!set) set = 1, memcpy(c0, m, 12); p->me.at[0] = c0[0] + 60 * cosf(a); p->me.at[1] = m[1]; p->me.at[2] = c0[2] + 60 * sinf(a); }
            else { if (J.mode == PARTY_INFECTION && J.out >> i & 1) { float best = 1e30f; for (int k = 0; k < players; k++) if (k != i && !(J.out >> k & 1)) { const float x = in[k].me.at[0] - p->me.at[0], z = in[k].me.at[2] - p->me.at[2]; if (x * x + z * z < best) best = x * x + z * z, yaw[i] = atan2f(x, z), p->me.at[1] = in[k].me.at[1]; } }
                p->me.at[0] += sinf(yaw[i]) * v * dt; p->me.at[2] += cosf(yaw[i]) * v * dt; }
            p->me.flags = J.mode == PARTY_SNAKE && !getenv("CROSS") && rnd() < 0.0006f ? PARTY_OUT : 0; p->me.killer = slot; memcpy(rx_party.snake[i].at, p->me.at, 12); rx_party.snake[i].up[1] = 1; continue; }
        const float* to = J.holder == PARTY_NOBODY ? J.ball : in[J.holder].me.at; float d[3], l = 0; for (int j = 0; j < 3; j++) d[j] = to[j] - p->me.at[j], l += d[j] * d[j]; l = sqrtf(l); memcpy(p->from, p->me.at, 12);
        if (down[i] > 0) down[i] -= dt; else if (rnd() < 0.0015f) down[i] = 3; else if (J.holder != i && l > 1) for (int j = 0; j < 3; j++) p->me.at[j] += d[j] / l * 30 * dt; else if (J.holder == i) p->me.at[0] += 20 * dt; p->me.flags = down[i] > 0 ? PARTY_WRECKED : 0; p->me.reach = 100; p->me.push[1] = 20000;
    }
    if (who != slot) { if (J.holder == PARTY_NOBODY) { if (!J.drops) memcpy(sim_ball, ball, 12); } } static int drops; const int was = J.holder; party_step(&J, in, who, who == slot ? ball : sim_ball, dt); if (J.drops != drops) drops = J.drops, memcpy(sim_ball, J.drop_at, 12), sim_ball[1] -= 6; if (was != J.holder) printf("    ball: %d -> %d\n", was == 255 ? -1 : was, J.holder == 255 ? -1 : J.holder); *out = J; return who == slot;
}
int main(int c, char** v) {
    setenv("RX_JOB_THREADS", "0", 1); struct rx_session* s = rx_session_create(DATA_DIR "/game"); rx_event_spec e; rx_session_event_default(&e); e.riders = 1; e.ai_difficulty = 0; e.vehicle_class = -1; strcpy(e.duration_type, "Rounds");
    players = c > 3 ? atoi(v[3]) : 2; e.duration = c > 4 ? atoi(v[4]) : 2; slot = c > 6 ? atoi(v[6]) : 0; who = 0; const int secs = c > 5 ? atoi(v[5]) : 40, mode = party_kind(v[2]);
    snprintf(e.location, sizeof e.location, "%s", v[1]); snprintf(e.event_type, sizeof e.event_type, "%s", v[2]); e.event_type_id = !strcmp(v[2], "Tag") ? 6 : !strcmp(v[2], "Snake") ? 5 : 22; e.track_id = 0; e.location_id = !strcmp(v[1], "FR_Alpine") ? 45 : !strcmp(v[1], "FR_Cheyenne") ? 46 : 47;
    party_ride_begin(mode, slot, players); party_begin(&J, mode, e.duration); rx_vita_zone = slot;
    printf("%s %s, %d players, gate %d:", v[1], v[2], players, slot); if (rx_session_event_load(s, &e)) return printf(" FAIL load: %s\n", rx_session_last_error(s)), 1; printf(" heap %.1f\n", top()); int last = -1, over = 0;
    for (int i = 0; i < 60 * secs && over < 60 * 6; i++) {
        static float m[96][16]; rx_session_bike_pose(s, m[0], 96); rx_pad p[4]; memset(p, 0, sizeof p); const float *b = R_.c.ball, dx = b[0] - m[0][12], dz = b[2] - m[0][14], turn = atan2f(dx * m[0][0] + dz * m[0][2], dx * m[0][8] + dz * m[0][10]), x = turn * 45000; p[0].lx = x > 32000 ? 32000 : x < -32000 ? -32000 : x; p[0].right_trigger = fabsf(turn) < 0.5f ? 200 : 110; if (rx_party.holder == 1) p[0].lx = 0, p[0].right_trigger = 255; if (mode != PARTY_TAG) p[0].lx = getenv("STRAIGHT") ? 0 : 9000, p[0].right_trigger = 190;
        if (getenv("NEAR")) { static int put, hit; if (!put && party_live() && mode == PARTY_TAG) { put = 1; for (int j = 0; j < 3; j++) sim_ball[j] = J.ball[j] = rx_party.ball[j] = m[0][12 + j] + m[0][8 + j] * 30; if (who == slot) rx_party.place = 1; }
            static const float up[3] = {0, 4, 0}; if (rx_party.holder == 1 && ++hit == 60 * atoi(getenv("NEAR"))) rx_session_bump(s, up, 1), puts("    we crash"); }
        rx_session_set_input(s, NULL, p, 1); rx_vita_party_step(s); if (rx_session_advance_dt(s, 1 / 60.0f)) return printf("FAIL step %d: %s\n", i, rx_session_last_error(s)), 1; party_ride_step(s, 1 / 60.0f, judge); over += J.over;
        if (getenv("HEAD") && rx_party.holder == 1 && i % 120 == 0) { /* the ball in the frames of the rider's bones: the one it does not move in carries it */
            static float r[96][16]; const int n = rx_session_rider_pose(s, r[0], 96); static rx_prop P[4096]; const int np = rx_session_props(s, P, 4096); for (int q = 0; q < np; q++) { const float* B = P[q].matrix; float dx = B[12] - b[0], dy = B[13] - b[1], dz = B[14] - b[2]; if (dx * dx + dy * dy + dz * dz > 0.5f) continue;
                printf("    ball prop %d entity %d flags %x:", q, P[q].entity_id, P[q].flags); for (int k = 0; k < n; k++) { float d[3] = {B[12] - r[k][12], B[13] - r[k][13], B[14] - r[k][14]}, l = d[0] * d[0] + d[1] * d[1] + d[2] * d[2]; if (l > 4) continue; printf(" %d(", k); for (int c = 0; c < 3; c++) printf("%.2f ", d[0] * r[k][4 * c] + d[1] * r[k][4 * c + 1] + d[2] * r[k][4 * c + 2]); printf("|"); for (int c = 0; c < 3; c++) printf("%.2f ", B[0] * r[k][4 * c] + B[1] * r[k][4 * c + 1] + B[2] * r[k][4 * c + 2]); printf(")"); } puts(""); } }
        if (mode != PARTY_TAG) { static int out; if (out != J.out) printf("  %.1f s: out %d -> %d (ours %d, killer %d)\n", i / 60.0f, out, J.out, R_.c.outside, rx_party.killer), out = J.out;
            if (i % 300 == 0 || R_.c.state != last) printf("      wall %.0f at %.0f %.0f %.0f half %.0f, energy %.2f, bounds %.1f, counts %d %d %d; trails %u %u %u, colours %08x %08x %08x\n", R_.c.radius, R_.c.centre[0], R_.c.centre[1], R_.c.centre[2], R_.c.half, R_.c.energy, R_.c.bounds, J.row[0].count, J.row[1].count, J.row[2].count, rx_vita_trails[0].head - rx_vita_trails[0].tail, rx_vita_trails[1].head - rx_vita_trails[1].tail, rx_vita_trails[2].head - rx_vita_trails[2].tail, rx_vita_trails[0].colour, rx_vita_trails[1].colour, rx_vita_trails[2].colour); }
        const int st = R_.c.state; if (st != last || i % 300 == 0 || (R_.s.holder != 255 && i % 120 == 0)) { printf("  %.1f s: state %d/%d done %d ended %d over %d, we %.0f %.0f %.0f%s, ball %.0f %.0f %.0f, holder %d/%d, times %.1f %.1f %.1f, wins %d %d %d\n", i / 60.0f, st, rx_session_get_state(s), R_.done, J.ended, J.over, R_.c.at[0], R_.c.at[1], R_.c.at[2], R_.c.wrecked ? " down" : "", b[0], b[1], b[2], rx_party.holder, J.holder == 255 ? -1 : J.holder, J.row[0].time, J.row[1].time, J.row[2].time, J.row[0].wins, J.row[1].wins, J.row[2].wins); last = st; }
    }
    return 0;
}
