/* bot <server or -> <host|join> <Activity/LEVEL's .ai file> <type> <location> <track> <laps> <class> [seconds]: a player without a Vita, riding a recording: in the lobby, through the race, and what it saw of the others at the end.
 * It keeps its files (App ID, name) in build/net/bot-<host|join>/ */
#include "online.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <unistd.h>
#include <zlib.h>
static double t0; static double now(void) { struct timeval t; gettimeofday(&t, NULL); return t.tv_sec + t.tv_usec * 1e-6; }
static void say(const char* f, ...) { va_list a; va_start(a, f); printf("%6.2f ", now() - t0); vprintf(f, a); puts(""); va_end(a); fflush(stdout); }
static ai_head H; static ai_rider R[16]; static int16_t* Q; static float (*AT)[2][3];
static void mat(const int16_t* x, const float* at, float* m) { float q[4]; for (int j = 0; j < 4; j++) q[j] = x[j]; const float n = 1 / sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3] + 1e-9f), w = q[0] * n, a = q[1] * n, b = q[2] * n, c = q[3] * n; const float o[16] = {1 - 2 * (b * b + c * c), 2 * (a * b + w * c), 2 * (a * c - w * b), 0, 2 * (a * b - w * c), 1 - 2 * (a * a + c * c), 2 * (b * c + w * a), 0, 2 * (a * c + w * b), 2 * (b * c - w * a), 1 - 2 * (a * a + b * b), 0, at[0] + x[4] / 128.0f, at[1] + x[5] / 128.0f, at[2] + x[6] / 128.0f, 1}; memcpy(m, o, 64); }
static float mb[96][16], mr[96][16];
/* Tag, Snake and Infection: no core here, so it stands in one recorded pose, goes straight for the ball (or whoever has it, or whoever is well), falls now and then, and counts its rounds as a core does */
static void play_party(int type, int rounds, double until) {
    const int mode = type == 6 ? PARTY_TAG : type == 5 ? PARTY_SNAKE : PARTY_INFECTION; net_party(mode, mode == PARTY_INFECTION ? 4 : rounds); const ai_rider* r = &R[0]; const uint32_t ch = 7 * (r->nb + r->nr), k = 600; uint32_t j = 0; for (int part = 0; part < 2; part++) for (uint32_t i = 0; i < (part ? r->nr : r->nb); i++, j++) mat(Q + k * ch + 7 * j, AT[k][part], (part ? mr : mb)[r->node[part][i]]);
    static float ob[96][16], om[96][16]; const float base[3] = {mb[r->node[0][0]][12], mb[r->node[0][0]][13], mb[r->node[0][0]][14]}, *z0 = mb[r->node[0][0]] + 8, yaw0 = atan2f(z0[0], z0[2]);
    float at[3] = {0}, yaw = 0, ball[3] = {0}, down = 0, home[3] = {0}; int placed = 0, state = 1, was = -9, ended = -1, turn = 0; double t = now(), since = t, sent = 0; party_me me; memset(&me, 0, sizeof me); me.killer = PARTY_NOBODY; party_state s; memset(&s, 0, sizeof s); s.holder = PARTY_NOBODY; srand(net_slot() * 77 + 5);
    while (now() < until) {
        usleep(16000); const double n = now(); const float dt = n - t; t = n; static net_pose a, b; float u; float other[3][3]; int have[3] = {0}, slot[3]; for (int i = 0; i < 3; i++) { net_rider o; if (net_rider_at(i, &o) && net_between(i, &a, &b, &u)) { have[i] = 1; slot[i] = o.slot; for (int q = 0; q < 3; q++) other[i][q] = b.at[0][q]; } }
        if (!placed) { for (int i = 0; i < 3 && !placed; i++) if (have[i]) { placed = 1; for (int q = 0; q < 3; q++) home[q] = at[q] = other[i][q]; at[0] += 40 + 20 * net_slot(); memcpy(ball, other[i], 12); ball[2] += 60; since = n; } if (!placed) continue; }
        if (state == 1 && n - since > 6) state = 2, since = n; if (state == 2 && s.ended != me.done) state = 3, since = n, me.done = s.ended; if (state == 3 && n - since > 3 && !s.over) { state = 1, since = n; ball[0] = home[0]; ball[1] = home[1]; ball[2] = home[2] + 60; for (int i = 0; i < 3; i++) if (have[i]) { memcpy(at, other[i], 12); at[0] += 40 + 20 * net_slot(); break; } }
        if (state == 2) { /* ride */
            const float* to = NULL; if (mode == PARTY_TAG) { if (s.holder == PARTY_NOBODY) to = s.ball; else if (s.holder != net_slot()) for (int i = 0; i < 3; i++) if (have[i] && slot[i] == s.holder) to = other[i]; } else if (mode == PARTY_INFECTION && s.out >> net_slot() & 1) for (int i = 0; i < 3; i++) if (have[i] && !(s.out >> slot[i] & 1)) to = other[i];
            static double next; if (n > next) next = n + 2 + rand() % 3, turn = rand() % 3 - 1; float d[3] = {sinf(yaw), 0, cosf(yaw)}; if (to) { d[0] = to[0] - at[0]; d[1] = to[1] - at[1]; d[2] = to[2] - at[2]; } else yaw += turn * 0.8f * dt; const float l = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) + 1e-3f; const float v = getenv("SPEED") ? atof(getenv("SPEED")) : 40;
            if (down > 0) down -= dt; else { if (rand() % 1000 < (getenv("FALLS") ? atoi(getenv("FALLS")) : 1)) down = 3; for (int q = 0; q < 3; q++) at[q] += d[q] / l * v * dt; if (to) yaw = atan2f(d[0], d[2]); }
        }
        me.playing = state == 2; static int cut; if (state != 2) cut = 0; else if (down > 0) cut = 1; me.flags = mode == PARTY_SNAKE ? cut ? PARTY_OUT : 0 : down > 0 ? PARTY_WRECKED : 0; me.killer = cut ? (net_slot() + 1) % 2 : PARTY_NOBODY; memcpy(me.at, at, 12); me.reach = 100; me.push[1] = 20000; const int drops = s.drops, holder = s.holder, ref = net_party_step(&me, ball, dt, &s); if (s.drops != drops) memcpy(ball, s.drop_at, 12), ball[1] -= 6; if (holder != s.holder) say("bot: ball %d -> %d%s", holder == 255 ? -1 : holder, s.holder == 255 ? -1 : s.holder, ref ? " (we say)" : "");
        if (state != was || s.ended != ended) say("bot: state %d, done %d, ended %d, won by %d, over %d, out %d; wins %d %d %d %d", was = state, me.done, ended = s.ended, s.winner, s.over, s.out, s.row[0].wins, s.row[1].wins, s.row[2].wins, s.row[3].wins);
        if (n - sent > 0.095) { sent = n; const float c = cosf(yaw - yaw0), w = sinf(yaw - yaw0); for (int part = 0; part < 2; part++) for (int i = 0; i < 96; i++) { const float* m = (part ? mr : mb)[i]; float* o = (part ? om : ob)[i]; memcpy(o, m, 64); for (int col = 0; col < 4; col++) { float x = m[4 * col], y = m[4 * col + 1], z = m[4 * col + 2]; if (col == 3) x -= base[0], y -= base[1], z -= base[2]; o[4 * col] = x * c + z * w + (col == 3 ? at[0] : 0); o[4 * col + 1] = y + (col == 3 ? at[1] : 0); o[4 * col + 2] = z * c - x * w + (col == 3 ? at[2] : 0); } } net_state(0, 0, ob, om); }
    }
}
int main(int c, char** v) {
    if (c < 9) return 1; t0 = now(); setvbuf(stdout, NULL, _IOLBF, 0); const int host = !strcmp(v[2], "host"); const double len = c > 9 ? atof(v[9]) : 120; const char* srv = strcmp(v[1], "-") ? v[1] : NULL; char dir[64]; snprintf(dir, sizeof dir, "build/net/bot-%s/", getenv("NAME") ? getenv("NAME") : v[2]);
    FILE* f = fopen(v[3], "rb"); if (!f || fread(&H, sizeof H, 1, f) != 1 || H.magic != AI_MAGIC || H.riders > 16) return puts("no recording"), 1; fread(R, sizeof *R, H.riders, f); fseek(f, H.points * 12 + H.frames * H.riders * 2, SEEK_CUR); uint32_t* where = malloc(H.riders * (H.blocks + 1) * 4); fread(where, 4, H.riders * (H.blocks + 1), f);
    const ai_rider* r = &R[0]; const uint32_t ch = 7 * (r->nb + r->nr); Q = malloc(H.frames * ch * 2); AT = malloc(H.frames * 24);
    for (uint32_t b = 0; b < H.blocks; b++) { const uint32_t n = b + 1 == H.blocks ? H.frames - b * AI_BLOCK : AI_BLOCK, z = where[b + 1] - where[b]; uint8_t *in = malloc(z), *raw = malloc(n * (24 + 2 * ch)); uLongf g = n * (24 + 2 * ch); fseek(f, where[b], SEEK_SET); fread(in, 1, z, f); if (uncompress(raw, &g, in, z)) return puts("bad block"), 1; memcpy(AT[b * AI_BLOCK], raw, n * 24); const uint8_t *lo = raw + n * 24, *hi = lo + n * ch; for (uint32_t j = 0; j < ch; j++) { int16_t s = 0; for (uint32_t k = 0; k < n; k++) Q[(b * AI_BLOCK + k) * ch + j] = s += (int16_t)(*lo++ | *hi++ << 8); } free(in); free(raw); }
    if (!net_start(dir, NULL, srv, say)) return puts("no App ID"), 1; int was = -1, asked = 0, readied = 0; net_view w; const net_event e = {atoi(v[4]), atoi(v[5]), atoi(v[6]), atoi(v[7]), atoi(v[8])};
    for (;; usleep(20000)) {
        net_look(&w); if (w.state != was) say("state %d %s", was = w.state, w.error); if (now() - t0 > len || w.state == PH_FAILED) return printf("bot: not begun, %d there, %s\n", w.n, w.error), 1; if (w.begun) break;
        if (w.state == PH_LOBBY && !asked) { if (host) asked = 1, net_host(&e); else if (w.nrooms) asked = 1, say("joins %s %d/%d", w.rooms[0].name, w.rooms[0].players, w.rooms[0].max), net_join(w.rooms[0].name); }
        if (host) net_ready(1); if (w.state == PH_ROOM && w.has_event && !readied && !host) { readied = 1; say("event %d %d %d, %d laps, class %d", w.ev.type, w.ev.location, w.ev.track, w.ev.duration, w.ev.vehicle_class); net_ready(1); }
        int all = w.n > 1; for (int i = 0; i < w.n; i++) all &= w.who[i].ready; if (w.n < (getenv("PLAYERS") ? atoi(getenv("PLAYERS")) : 2)) all = 0; if (host && all && readied++ > 50) net_begin(), readied = -100000;
    }
    net_stop(); const uint8_t* nodes[2] = {r->node[0], r->node[1]}; const int n[2] = {r->nb, r->nr}; const int many = net_race(dir, NULL, srv, &r->look, NULL, nodes, n, say); say("race of %d, gate %d", many, net_slot()); usleep(1500000); if (getenv("PRESS")) { /* rides a lot too: loaded after LOAD seconds, presses Start PRESS seconds after everyone can (below 0: never) */ usleep(1e6 * (getenv("LOAD") ? atof(getenv("LOAD")) : 0)); net_lot_loaded(); double at = 0; const double p = atof(getenv("PRESS")); while (net_lot() < 2 && now() - t0 < len) { if (net_lot() && !at) at = now(), say("bot: begin event is up"); if (at && p >= 0 && now() - at > p) net_lot_begin(); usleep(5000); } say("bot: to the gate"); }
    net_loaded(); while (net_go() == NET_WAIT && now() - t0 < len) usleep(5000); say("go %d", net_go());
    if (atoi(v[4]) == 6 || atoi(v[4]) == 5 || atoi(v[4]) == 22) { play_party(atoi(v[4]), atoi(v[7]), t0 + len); net_stop(); return 0; }
    const double start = now(), gate = getenv("GATE") ? atof(getenv("GATE")) : 8; int seen = 0, jumps = 0, done = 0; float last[3] = {0}, worst = 0, low = 1e9f, high = -1e9f; double lt = 0;
    while (now() - t0 < len) {
        double s = now() - start - gate; if (s < 0) s = 0; uint32_t k = s * 60 / AI_STEP; if (k >= H.frames) k = H.frames - 1; uint32_t j = 0; for (int part = 0; part < 2; part++) for (uint32_t i = 0; i < (part ? r->nr : r->nb); i++, j++) mat(Q + k * ch + 7 * j, AT[k][part], (part ? mr : mb)[r->node[part][i]]);
        static net_pose na, nb_; float nt; if (getenv("AHEAD") && net_between(0, &na, &nb_, &nt)) { /* parked in front of the first rider, facing as it was recorded */
            static float f[16]; mat(nb_.q, nb_.at[0], f); const float l = sqrtf(f[8] * f[8] + f[10] * f[10]) + 1e-6f, a = atof(getenv("AHEAD")), side = 11, d[3] = {nb_.at[0][0] + f[8] / l * a + f[10] / l * side - mb[r->node[0][0]][12], nb_.at[0][1] - mb[r->node[0][0]][13], nb_.at[0][2] + f[10] / l * a - f[8] / l * side - mb[r->node[0][0]][14]};
            for (int k = 0; k < 96; k++) for (int j = 0; j < 3; j++) mb[k][12 + j] += d[j], mr[k][12 + j] += d[j]; }
        int laps = 0; while (laps < (int)H.laps && r->lap[laps] && r->lap[laps] <= s * 60) laps++; net_state(laps, 0, mb, mr); if (!done && laps >= atoi(v[7])) done = 1, net_finish(r->lap[atoi(v[7]) - 1], r->best[atoi(v[7]) - 1]), say("finished");
        static net_pose a, b; float t; if (net_between(0, &a, &b, &t)) { float p[3]; for (int q = 0; q < 3; q++) p[q] = a.at[0][q] + (b.at[0][q] - a.at[0][q]) * t; const float d = sqrtf((p[0] - last[0]) * (p[0] - last[0]) + (p[2] - last[2]) * (p[2] - last[2])), sp = lt ? d / (now() - lt) : 0; if (seen++ && sp > 200) jumps++; else if (sp > worst) worst = sp; for (int q = 0; q < 2; q++) { const float x = p[q * 2]; if (x < low) low = x; if (x > high) high = x; } memcpy(last, p, 12); lt = now(); }
        usleep(100000);
    }
    net_rider o; const int k = net_rider_at(0, &o); printf("bot: %d riders; saw the first %d times (%s), %d jumps, fastest %.0f ft/s, area %.0f..%.0f, now at %.0f %.0f %.0f, laps %d, finish %u, gone %d\n", many, seen, k ? o.name : "-", jumps, worst, low, high, last[0], last[1], last[2], k ? o.laps : -1, k ? o.finish : 0, k ? o.gone : -1); net_stop(); return 0;
}
