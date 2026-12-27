/* ---- computer riders, recorded on the Mac (app/pack.h: ai_head) and played back: positions only, no physics. The third core reads and unpacks them
 * a few seconds ahead; the drawing side poses the ones in view between two recorded frames. As the SHIELD viewer's fastai.inc, which these rules are from:
 * contact, falls and their numbers are the port's, not the game's. ---- */
#include <zlib.h>
#include "along.h"
#include "../net/online.h"
#define RIVALS 6
#define FIELD 11 /* all there can be in a race: a career race has its whole field, of whom RIVALS are drawn */
static ui_results g_results; /* the core's own table */
typedef struct { volatile int block; int16_t* q; float (*at)[2][3]; } ai_part; /* a block, unpacked: frame by frame */
typedef struct { ai_part part[2]; volatile int want; int down; uint32_t delay, cool, met; float push[3], vel[3], fall[3], bike[16], spot[3]; int shown; body b[2]; float mb[96][16], mr[96][16]; } rival;
static int g_chase; /* testing: ride into the other player */
static int g_online; /* how many race; 0: not a multiplayer race */
static struct { int who[RIVALS], prog; net_pose a, b; } N; /* prog: laps and way along, ours */
static struct { int n, all, me, ahead, filler, finish; ai_head h; ai_rider r[FIELD]; /* n are drawn, all are placed */ float (*line)[3]; uint16_t* along; uint32_t* where; rival v[RIVALS]; uint32_t last, safe, mine; float shift[3]; FILE* f; uint8_t *z, *raw; uint32_t room; } A = {.filler = -1};
#include "challenge.inc"
int rx_session_bump(struct rx_session* s, const float dv[3], int32_t crash);
static struct { volatile int due; float dv[3]; int crash; } g_bump; /* for the game's thread: filled while due is 0 */
static void ai_path(char* o, int n, const char* activity, const char* level, int track, int class, int skill) { snprintf(o, n, "%s-%s-%d-c%d-%d.ai", activity, level, track, class, skill); }
static int ai_listed(const char* k) {
    static char (*all)[80]; static int n = -1; if (n < 0) { n = 0; all = malloc(1024 * 80); const SceUID d = sceIoDopen(DIR "ai"); SceIoDirent e; memset(&e, 0, sizeof e); while (d >= 0 && n < 1024 && sceIoDread(d, &e) > 0) { snprintf(all[n++], 80, "%s", e.d_name); memset(&e, 0, sizeof e); } if (d >= 0) sceIoDclose(d); }
    for (int i = 0; i < n; i++) if (!strcasecmp(all[i], k)) return 1; return 0;
}
int gfx_ai_here(const char* activity, const char* level, int track, int class, int skill, int laps) { char k[80]; ai_path(k, sizeof k, activity, level, track, class, skill); return laps <= AI_RECORDED_LAPS && ai_listed(k); }
/* a career race's: the series' laps, and a take of its own for each of its races */
static void ai_name(char* o, int n, const ev_choice* e) {
    if (!e->series) { ai_path(o, n, e->activity, e->level, e->track_id, e->vehicle_class, e->ai_skill); return; }
    const char take = e->format == SERIES_MOTO ? e->round == ROUND_LAST ? 'm' : 'a' : e->format == SERIES_HEAT ? e->round == ROUND_LAST ? 'c' : e->round == ROUND_LCQ ? 'b' : 'a' : e->format == SERIES_FREESTYLE ? "xyz"[e->take % 3] : "aaaeoafsr"[e->format];
    char more[8] = ""; if (e->format == SERIES_ELIMINATOR) snprintf(more, sizeof more, "%d", e->riders);
    snprintf(o, n, "C-%s-%s-%d-c%d-%d%c%s.ai", e->activity, e->level, e->track_id, e->ai_class, e->duration, take, more);
}
int gfx_field_here(const ev_choice* e) {
    if (!e->series || e->format == SERIES_OUTRUN) return 1; ev_choice c = *e; char k[80]; for (c.round = ROUND_FIRST; c.round <= ROUND_LAST; c.round++) { ai_name(k, sizeof k, &c); if (!ai_listed(k)) return 0; } return 1;
}
/* one block of one rider into its buffer */
static void ai_unpack(int i, int block) {
    const ai_rider* r = &A.r[i]; ai_part* p = &A.v[i].part[block & 1]; if (block >= (int)A.h.blocks || p->block == block) return; const uint32_t* w = A.where + i * (A.h.blocks + 1) + block, c = 7 * (r->nb + r->nr), n = block + 1 == (int)A.h.blocks ? A.h.frames - block * AI_BLOCK : AI_BLOCK;
    __atomic_store_n(&p->block, -1, __ATOMIC_SEQ_CST); uLongf got = n * (24 + 2 * c); fseek(A.f, w[0], SEEK_SET); if (fread(A.z, 1, w[1] - w[0], A.f) != w[1] - w[0] || uncompress(A.raw, &got, A.z, w[1] - w[0]) != Z_OK || got != n * (24 + 2 * c)) return;
    memcpy(p->at, A.raw, n * 24); const uint8_t *lo = A.raw + n * 24, *hi = lo + n * c; for (uint32_t j = 0; j < c; j++) { int16_t v = 0; for (uint32_t k = 0; k < n; k++) p->q[k * c + j] = v += (int16_t)(*lo++ | *hi++ << 8); }
    __atomic_store_n(&p->block, block, __ATOMIC_RELEASE);
}
static void* ai_reader(void* unused) {
    sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(), SCE_KERNEL_CPU_MASK_USER_2); sceKernelChangeThreadPriority(sceKernelGetThreadId(), 170);
    while (!g_quit) { for (int i = 0; i < A.n; i++) { const int w = A.v[i].want; ai_unpack(i, w); ai_unpack(i, w + 1); } sceKernelDelayThread(100000); } return NULL;
}
static int riders_open(const ev_choice* e) {
    if (e->ai_skill <= 0 || (e->series && e->format == SERIES_OUTRUN) || (!g_set.riders && !e->series)) return 0; char k[80], path[160]; ai_name(k, sizeof k, e); snprintf(path, sizeof path, DIR "ai/%s", k); FILE* f = A.f = fopen(path, "rb"); if (!f) { say("no recording %s", k); return 0; }
    if (fread(&A.h, sizeof A.h, 1, f) != 1 || (A.h.magic != AI_MAGIC && A.h.magic != AI_MAGIC_FIELD)) return 0; const uint32_t kept = A.h.riders; uint32_t posed = kept; const int whole = A.h.magic == AI_MAGIC_FIELD; if (whole && fread(&posed, 4, 1, f) != 1) return 0; int n = posed < RIVALS ? posed : RIVALS; if (n > g_set.riders) n = g_set.riders; if (g_fell > 1) n = 0;
    const int all = !whole ? n : kept < FIELD ? kept : FIELD; const long at = ftell(f); fread(A.r, sizeof *A.r, all, f); fseek(f, at + kept * sizeof *A.r, SEEK_SET); A.line = malloc(A.h.points * 12 + 4); A.along = malloc(A.h.frames * kept * 2 + 4); A.where = malloc(posed * (A.h.blocks + 1) * 4 + 4);
    if (!A.line || !A.along || !A.where || fread(A.line, 12, A.h.points, f) != A.h.points || fread(A.along, 2, A.h.frames * kept, f) != A.h.frames * kept || fread(A.where, 4, posed * (A.h.blocks + 1), f) != posed * (A.h.blocks + 1)) return 0;
    for (uint32_t i = 0; n && i < n * (A.h.blocks + 1) - 1; i++) if (A.where[i + 1] - A.where[i] > A.room) A.room = A.where[i + 1] - A.where[i]; A.z = malloc(A.room + 4); A.raw = malloc(AI_BLOCK * (24 + 14 * 192)); if (!A.z || !A.raw) return 0;
    for (int i = 0; i < n; i++) {
        rival* v = &A.v[i]; for (int k = 0; k < 2; k++) { v->part[k].block = -1; v->part[k].q = malloc(AI_BLOCK * 14 * (A.r[i].nb + A.r[i].nr)); v->part[k].at = malloc(AI_BLOCK * 24); if (!v->part[k].q || !v->part[k].at) return 0; }
        for (int k = 0; k < 96; k++) for (int j = 0; j < 16; j++) v->mb[k][j] = v->mr[k][j] = j % 5 == 0; ai_unpack(i, 0); ai_unpack(i, 1); if (!body_load(&v->b[0], &A.r[i].look, 1, &g_vram) || !body_load(&v->b[1], &A.r[i].look, 2, &g_vram)) { say("no pictures for rider %d", i); return 0; }
        say("rider %d: %s, %u + %u points near, %u + %u far", i, A.r[i].name, (unsigned)v->b[0].skins, (unsigned)v->b[0].stills, (unsigned)v->b[1].skins, (unsigned)v->b[1].stills);
    }
    notes_read(f, kept); A.n = n; A.all = all; say("%d recorded riders of %s, %u frames; pictures and shapes now %u KB", n, k, (unsigned)A.h.frames, (unsigned)(g_vram.total >> 10)); return all;
}
/* the others of a multiplayer race: loaded as they are heard of, on the drawing side */
static void online_line(const ev_choice* e) { /* the race's way, from any recording of this event: for the places */
    static const int skill[] = {80, 95, 105, 120}; for (int c = 0; c < 12 && !A.line; c++) for (int k = 0; k < 4 && !A.line; k++) {
        char name[80], path[160]; ai_path(name, sizeof name, e->activity, e->level, e->track_id, c, skill[k]); snprintf(path, sizeof path, DIR "ai/%s", name); FILE* f = fopen(path, "rb"); if (!f) continue;
        if (fread(&A.h, sizeof A.h, 1, f) == 1 && A.h.magic == AI_MAGIC && !fseek(f, sizeof A.h + A.h.riders * sizeof *A.r, SEEK_SET) && (A.line = malloc(A.h.points * 12)) && fread(A.line, 12, A.h.points, f) != A.h.points) free(A.line), A.line = NULL; fclose(f); }
    if (!A.line) A.h.points = 0;
}
static void online_load(int most, uint32_t room) { /* so many at a time; those who fit in so much graphics memory */
    for (int i = 0; g_online && i < NET_RIDERS - 1; i++) {
        int k = 0; while (k < A.n && N.who[k] != i) k++; net_rider r; if (k < A.n || A.n == RIVALS || !net_rider_at(i, &r)) continue; static int bad; if (bad >> i & 1) continue;
        ai_rider* o = &A.r[A.n]; rival* v = &A.v[A.n]; memset(o, 0, sizeof *o); o->look = r.look; if (r.parts.n) gfx_parts(r.look.vehicle, r.parts.model, r.parts.part, r.parts.n); snprintf(o->name, sizeof o->name, "%s", r.name); o->nb = r.nb; o->nr = r.nr; memcpy(o->node, r.node, sizeof o->node);
        const uint32_t need = room != ~0u ? body_need(&o->look) : 0; if (need > room) { static int told; if (!(told >> i & 1)) told |= 1 << i, say("online rider %d waits for the race: %u KB needed, %u free", A.n + 1, (unsigned)(need >> 10), (unsigned)(room >> 10)); continue; }
        for (int j = 0; j < 96; j++) for (int c = 0; c < 16; c++) v->mb[j][c] = v->mr[j][c] = c % 5 == 0; if (!body_load(&v->b[0], &o->look, 1, &g_vram) || !body_load(&v->b[1], &o->look, 2, &g_vram)) { say("no pictures for an online rider"); bad |= 1 << i; continue; }
        N.who[A.n++] = i; A.all = A.n; if (need) say("online rider %d in: %u KB of %u", A.n, (unsigned)(need >> 10), (unsigned)(room >> 10)); else say("online rider %d in", A.n); if (!--most) return;
    }
}
/* the nodes the others need of us: those the simpler models hang on */
static void online_nodes(const body_choice* c, uint8_t node[2][96], int n[2]) {
    uint8_t mark[2][96] = {{0}}; mark[0][0] = mark[1][0] = 1; int32_t at[72]; if (!bodies_open()) return;
    for (int g = -1; g < (int)c->ngear; g++) for (int level = 1; level < 3; level++) { const body_set* s = body_find(g < 0 ? c->vehicle : c->gear[g], g >= 0, level); for (uint32_t k = 0; s && k < s->n; k++) { const body_piece* p = &B.p[B.l[s->first + k]]; FILE* f; if (p->nbones > 72 || !(f = body_seek(p->bones)) || fread(at, 4, p->nbones, f) != p->nbones) continue; for (uint32_t j = 0; j < p->nbones; j++) if (at[j] >= 0 && at[j] < 96) mark[g >= 0][at[j]] = 1; } }
    for (int k = 0; k < 2; k++) { n[k] = 0; for (int j = 0; j < 96; j++) if (mark[k][j]) node[k][n[k]++] = j; }
}
static void riders_start(void) { if (!A.n || g_online) return; pthread_t t; pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setstacksize(&a, 64 << 10); pthread_create(&t, &a, ai_reader, NULL); }
static void ai_matrix(const float* q, const float* p, float* m) {
    const float n = 1 / sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3] + 1e-12f), w = q[0] * n, x = q[1] * n, y = q[2] * n, z = q[3] * n;
    m[0] = 1 - 2 * (y * y + z * z); m[1] = 2 * (x * y + w * z); m[2] = 2 * (x * z - w * y); m[3] = 0; m[4] = 2 * (x * y - w * z); m[5] = 1 - 2 * (x * x + z * z); m[6] = 2 * (y * z + w * x); m[7] = 0;
    m[8] = 2 * (x * z + w * y); m[9] = 2 * (y * z - w * x); m[10] = 1 - 2 * (x * x + y * y); m[11] = 0; m[12] = p[0]; m[13] = p[1]; m[14] = p[2]; m[15] = 1;
}
/* turn a matrix about the line through `pivot` along the level unit vector (ax, 0, az) */
static void ai_tip(float* m, const float* pivot, float ax, float az, float c, float sn) {
    for (int col = 0; col < 4; col++) {
        float v[3] = {m[4 * col], m[4 * col + 1], m[4 * col + 2]}; if (col == 3) for (int j = 0; j < 3; j++) v[j] -= pivot[j];
        const float d = (ax * v[0] + az * v[2]) * (1 - c), x[3] = {-az * v[1], az * v[0] - ax * v[2], ax * v[1]}; for (int j = 0; j < 3; j++) m[4 * col + j] = v[j] * c + x[j] * sn + (j == 0 ? ax * d : j == 2 ? az * d : 0) + (col == 3 ? pivot[j] : 0);
    }
}
static void ai_level(const float* m, float* o) { const float d = sqrtf(m[8] * m[8] + m[10] * m[10]); o[0] = d > 0.01f ? m[8] / d : 1; o[1] = d > 0.01f ? m[10] / d : 0; }
#define AI_FALL 21 /* ticks to the ground */
#define AI_LIE 150 /* until it starts to get up */
#define AI_UP 30
#define AI_REACH 2.4f
#define CAR 2.7f /* half as wide: a UTV, buggy or truck. Contact shoves those, it does not put them down */
typedef struct { float side, half; } extent; /* side: half its width, half: half the line its contact is measured from */
static extent g_mine = {AI_REACH / 2, 2.3f}, g_theirs[RIVALS]; /* a bike's; online, where trucks and buggies meet, from the joints (the tyres stand a little outside theirs) */
static extent extent_of(float aside, float before, float behind) { extent e = {AI_REACH / 2, 2.3f}; if (aside > 1.6f && aside < 6 && before - behind < 24) e.side = aside + 0.5f, e.half = fmaxf((before - behind) / 2 - 0.8f, 1); return e; }
static float ai_gap(const float* a, const float* af, const float* b, const float* bf, float ha, float hb, float* n) { /* the closest of two level lines along the vehicles */
    float best = 1e9f; for (int u = -4; u <= 4; u++) for (int v = -4; v <= 4; v++) { const float dx = a[0] + af[0] * u * ha / 4 - b[0] - bf[0] * v * hb / 4, dz = a[2] + af[1] * u * ha / 4 - b[2] - bf[1] * v * hb / 4, d = dx * dx + dz * dz; if (d < best) best = d, n[0] = dx, n[1] = 0, n[2] = dz; }
    const float d = sqrtf(best); if (d > 0.05f) n[0] /= d, n[2] /= d; else n[0] = 1, n[2] = 0; return d;
}
/* bumps: slow ones push both apart, above 20 ft/s of closing speed the one run into goes down, above 35 both */
static void replay_note(uint32_t tick, int rider, int down, const float* fall, float px, float pz); static void replay_notes(uint32_t tick);
#include "replay_state.inc"
static void size_with(const float* m, const float* d, float* e) { const float x = fabsf(d[0] * m[0] + d[1] * m[1] + d[2] * m[2]), z = d[0] * m[8] + d[1] * m[9] + d[2] * m[10]; e[0] = fmaxf(e[0], x); e[1] = fmaxf(e[1], z); e[2] = fminf(e[2], z); }
static void size_said(const char* who, const float* e, extent x) { say("%s vehicle: joints to %.2f ft aside, %.2f before, %.2f behind; %.1f ft wide to contact", who, e[0], e[1], e[2], x.side * 2); }
static void riders_size(const shot* o) { float e[3] = {0}; const float* m = o->bike[0]; for (int k = 1; k < o->nb; k++) { const float d[3] = {o->bike[k][12] - m[12], o->bike[k][13] - m[13], o->bike[k][14] - m[14]}; size_with(m, d, e); } g_mine = extent_of(e[0], e[1], e[2]); size_said("our", e, g_mine); }
static void riders_contact(const shot* o, uint32_t tick) {
    { static int told; if (g_online && tick && o->nb && !told++) riders_size(o); }
    if (RP.on == 2) { replay_notes(tick); return; }
    if (!g_set.rider_contact || !tick || !o->nb || g_bump.due) return; float dv[3] = {0}, mine[2]; int crash = 0, touched = 0;
    for (int i = 0; g_online && i < A.n; i++) { float push[3]; int fall; if (!net_was_hit(N.who[i], push, &fall)) continue; rival* v = &A.v[i]; if (o->wrecked || tick < A.safe || tick < v->met) continue; for (int j = 0; j < 3; j++) dv[j] += push[j]; crash |= fall; touched = 1; v->met = tick + 45; v->cool = tick + 30; say("online rider %d hit us: %.1f ft/s%s", i, sqrtf(push[0] * push[0] + push[2] * push[2]), fall ? ", we go down" : ""); }
    if (o->wrecked) { A.safe = tick + 150; return; } if (tick < A.safe) return;
    const float* me = o->bike[0]; ai_level(me, mine);
    for (int i = 0; i < A.n; i++) {
        if (g_chase && tick % 20 == 0) { const float *a = o->bike[0], *b = A.v[i].bike; float f[2]; ai_level(a, f); say("ram: tick %u, %.1f ahead, %.1f aside, %.1f up; cool %d safe %d", (unsigned)tick, (b[12] - a[12]) * f[0] + (b[14] - a[14]) * f[1], (b[12] - a[12]) * f[1] - (b[14] - a[14]) * f[0], b[13] - a[13], (int)(A.v[i].cool - tick), (int)(A.safe - tick)); }
        const extent bike = {AI_REACH / 2, 2.3f}, them = g_online && g_theirs[i].side > 0 ? g_theirs[i] : bike; const float reach = g_mine.side + them.side; rival* v = &A.v[i]; const float* m = v->bike; if (v->down || tick < v->cool ) continue; const float cx = m[12] - me[12], cz = m[14] - me[14]; if (cx * cx + cz * cz > (reach > 3 ? 400 : 64) || fabsf(m[13] - me[13]) > 3.5f) continue;
        float theirs[2], n[3]; ai_level(m, theirs); const float gap = ai_gap(me + 12, mine, m + 12, theirs, g_mine.half, them.half, n); if (gap >= reach) continue; /* n: from them to us */
        const float we = -(o->b.velocity[0] * n[0] + o->b.velocity[2] * n[2]), they = v->vel[0] * n[0] + v->vel[2] * n[2], closing = we + they; v->cool = tick + 20; touched = 1;
        if (closing > 20 && tick > 180) { const int both = closing > 35; if (!g_online && (both || we > they)) { v->down = 1; for (int j = 0; j < 3; j++) v->fall[j] = -n[j]; say("rider %d goes down", i); } if ((both || we <= they) && g_mine.side < CAR) crash = 1; } /* the first 3 s are a pack leaving the gate: bumps only */
        const float shove = fmaxf(closing, 0) * 0.4f + fminf(reach - gap, AI_REACH) * 1.5f; dv[0] += n[0] * shove; dv[2] += n[2] * shove; if (g_online) { const float theirs_dv[3] = {-n[0] * shove, 0, -n[2] * shove}; const int fall = closing > 20 && tick > 180 && (closing > 35 || we > they) && them.side < CAR; if (tick >= v->met) net_hit(N.who[i], theirs_dv, fall), say("we touch online rider %d: %.1f ft apart, closing %.1f ft/s%s", i, gap, closing, fall ? ", they go down" : ""); v->met = tick + 45; } v->push[0] -= n[0] * (AI_REACH - gap) * 0.5f; v->push[2] -= n[2] * (AI_REACH - gap) * 0.5f; replay_note(tick, i, v->down, v->fall, -n[0] * (AI_REACH - gap) * 0.5f, -n[2] * (AI_REACH - gap) * 0.5f);
    }
    if (touched) { memcpy(g_bump.dv, dv, 12); g_bump.crash = crash; if (crash) A.safe = tick + 150, say("we go down"); __atomic_store_n(&g_bump.due, 1, __ATOMIC_RELEASE); }
}
/* a replay went back, or jumped: what befell the rivals until then, once more */
static int gone_by(int i, uint32_t tick) { return E.gone[i] && (RP.on != 2 || E.when[i] <= tick); }
static void riders_again(uint32_t tick) {
    for (int i = 0; i < A.n; i++) { rival* v = &A.v[i]; v->delay = v->down = 0; memset(v->push, 0, sizeof v->push); } RP.note_at = 0;
    for (uint32_t t = 0; t < tick; t++) { replay_notes(t); for (int i = 0; i < A.n; i++) { rival* v = &A.v[i]; if (v->down) { v->delay++; if (++v->down >= AI_LIE + AI_UP) v->down = 0; } else for (int j = 0; j < 3; j++) v->push[j] *= 0.97f; } }
}
/* where every rider is at the race's clock, each by its own (one that fell is that much later); the bones only of those in view */
static void riders_pose(const shot* o, const float vp[16]) {
    if (!A.all || (!g_online && !A.h.frames)) return; const uint32_t tick = (uint32_t)o->clock; if (RP.on == 2 && (tick < A.last || tick - A.last > 90)) riders_again(tick), A.last = tick; const uint32_t step = tick - A.last; A.last = tick;
    if (!g_online && A.filler < 0 && o->nb && !o->clock && o->state == RX_SESSION_COUNTDOWN) { /* the recording's own rider stood somewhere else than we do: whoever has our spot starts from theirs, and merges over 6 s */
        float best = 9; for (int i = 0; i < A.n; i++) { const float *p = A.v[i].part[0].at[0][0], dx = p[0] - o->bike[0][12], dz = p[2] - o->bike[0][14]; if (dx * dx + dz * dz < best) best = dx * dx + dz * dz, A.filler = i; }
        if (A.filler >= 0) { for (int j = 0; j < 3; j++) A.shift[j] = A.h.start[j] - A.v[A.filler].part[0].at[0][0][j]; say("rider %d moves %.1f %.1f ft to the free spot", A.filler, A.shift[0], A.shift[2]); }
    }
    const float blend = o->clock < 360 ? 1 - o->clock / 360 : 0; A.ahead = 0; if (o->nb && tick && A.h.points) A.me = ai_along(A.line, A.h.points, A.me, o->bike[0] + 12);
    for (int i = A.n; i < A.all; i++) { const uint32_t f = tick / AI_STEP; A.ahead += tick && !gone_by(i, tick) && A.along[(f < A.h.frames ? f : A.h.frames - 1) * A.h.riders + i] > A.me; } /* those not drawn */
    for (int i = 0; i < A.n; i++) {
        rival* v = &A.v[i]; const ai_rider* r = &A.r[i]; v->shown = 0; if (gone_by(i, tick)) { v->bike[13] = 1e9f; continue; } /* out of the race, and out of the way */ if (v->down) { v->delay += step; v->down += step; if (v->down >= AI_LIE + AI_UP) v->down = 0, v->cool = tick + 120; }
        const uint32_t c = 7 * (r->nb + r->nr); float t, span = AI_STEP; const float (*pa)[3], (*pb)[3]; const int16_t *qa, *qb;
        if (g_online) {
            net_rider now; if (!net_rider_at(N.who[i], &now)) continue; const int prog = now.laps << 16 | now.along; A.ahead += tick && !now.gone && prog > N.prog; if (now.finish && o->hud.num_laps >= 1 && o->hud.num_laps <= AI_LAPS) A.r[i].lap[o->hud.num_laps - 1] = now.finish, A.r[i].best[o->hud.num_laps - 1] = now.best;
            if (!net_between(N.who[i], &N.a, &N.b, &t)) { v->bike[13] = 1e9f; continue; } /* nothing to touch */ pa = N.a.at; pb = N.b.at; qa = N.a.q; qb = N.b.q; span = fmaxf(N.b.clock - N.a.clock, 1);
        } else {
        const float mine = fmaxf(o->clock - v->delay, 0) / AI_STEP; int f = (int)mine; t = mine - f; if (f > (int)A.h.frames - 2) f = A.h.frames - 2, t = 1; A.ahead += tick && A.along[f * A.h.riders + i] > A.me;
        const int block = f / AI_BLOCK, k = f % AI_BLOCK, over = k == AI_BLOCK - 1; v->want = block; const ai_part *a = &v->part[block & 1], *b = over ? &v->part[(block + 1) & 1] : a;
        if (__atomic_load_n(&a->block, __ATOMIC_ACQUIRE) != block || __atomic_load_n(&b->block, __ATOMIC_ACQUIRE) != block + over) { static int late; if (late++ < 5) say("rider %d not read in time", i); continue; }
        const int kb = over ? 0 : k + 1; pa = a->at[k]; pb = b->at[kb]; qa = a->q + k * c; qb = b->q + kb * c;
        }
        float off[3]; const float keep = v->down ? 1 : powf(0.97f, step);
        if (g_online) { float d = 0; for (int j = 0; j < 3; j++) { const float a = (pb[0][j] - pa[0][j]) * (60.0f / span) - v->vel[j]; d += a * a; } if (d > 3600) v->cool = v->met = tick + 60; } /* put back on the track, not ridden there: nothing to run into for a moment */
        for (int j = 0; j < 3; j++) { v->vel[j] = v->down ? 0 : (pb[0][j] - pa[0][j]) * (60.0f / span); v->push[j] *= keep; off[j] = g_online ? 0 : v->push[j] + (i == A.filler ? A.shift[j] * blend : 0); }
        /* the root alone first: enough for contact, and to see whether the rest is needed */
        float q[4], p[3]; for (int root = 1; root >= 0; root--) {
            for (uint32_t n = 0; n < (root ? 1 : r->nb + r->nr); n++) {
                const int part = n >= r->nb; const int16_t *x = qa + 7 * n, *y = qb + 7 * n; float d = 0; for (int j = 0; j < 4; j++) d += (float)x[j] * y[j]; const float u = d < 0 ? -t : t; for (int j = 0; j < 4; j++) q[j] = x[j] * (1 - t) + y[j] * u;
                for (int j = 0; j < 3; j++) { const float s = pa[part][j] + x[4 + j] / 128.0f; p[j] = s + (pb[part][j] + y[4 + j] / 128.0f - s) * t + off[j]; } ai_matrix(q, p, root ? v->bike : part ? v->mr[r->node[1][n - r->nb]] : v->mb[r->node[0][n]]);
            }
            if (root && g_online && tick && !g_theirs[i].side) { float e[3] = {0}; for (int n = 1; n < r->nb; n++) { float d[3]; for (int j = 0; j < 3; j++) d[j] = (qa[7 * n + 4 + j] - qa[4 + j]) / 128.0f; size_with(v->bike, d, e); } g_theirs[i] = extent_of(e[0], e[1], e[2]); size_said("their", e, g_theirs[i]); }
            if (!root) break; const float *m = v->bike, lo[3] = {m[12] - 6, m[13] - 5, m[14] - 6}, hi[3] = {m[12] + 6, m[13] + 8, m[14] + 6}, dx = m[12] - g_eye[0], dz = m[14] - g_eye[2], d2 = dx * dx + dz * dz; if (d2 > 1200 * 1200 || outside(vp, lo, hi)) break; v->shown = d2 < 70 * 70 ? 1 : 2;
        }
        const float tipped = !v->down ? 0 : v->down < AI_FALL ? (float)v->down / AI_FALL : v->down < AI_LIE ? 1 : fmaxf(0, 1 - (float)(v->down - AI_LIE) / AI_UP);
        if (tipped > 0 && v->shown) { /* over onto its side, away from the hit; the rider thrown a little further */
            float head[2]; ai_level(v->bike, head); const float angle = (v->fall[0] * head[1] - v->fall[2] * head[0] > 0 ? 1.45f : -1.45f) * tipped, cs = cosf(angle), sn = sinf(angle), pivot[3] = {v->bike[12], v->bike[13] - 1.5f, v->bike[14]};
            for (uint32_t n = 0; n < r->nb; n++) ai_tip(v->mb[r->node[0][n]], pivot, head[0], head[1], cs, sn); for (uint32_t n = 0; n < r->nr; n++) { float* m = v->mr[r->node[1][n]]; ai_tip(m, pivot, head[0], head[1], cs, sn); m[12] += v->fall[0] * 2.5f * tipped; m[14] += v->fall[2] * 2.5f * tipped; }
        }
    }
    riders_contact(o, tick);
}
static int riders_draw(const float vp[16]) { int n = 0; for (int i = 0; i < A.n; i++) { rival* v = &A.v[i]; if (v->shown) body_draw(&v->b[v->shown - 1], v->mb, 96, v->mr, 96, vp), n++; } return n; }
static void riders_shade(const float vp[16]) {
    if (!A.n) return; depth(SCE_GXM_DEPTH_FUNC_LESS_EQUAL, 0); sceGxmSetFragmentProgram(g_ctx, g_fshade);
    for (int i = 0; i < A.n; i++) { pack_vert* v = g_extra[g_frame % 3] + 33 + CLODS * 3 + 33 * i; if (A.v[i].shown && shade(A.v[i].bike, A.v[i].b[0].bike, v)) draw(1, vp, v, g_extra_i, 16 * 9); }
    depth(SCE_GXM_DEPTH_FUNC_LESS_EQUAL, 1);
}
static uint32_t ai_home(int i, int laps) { const uint32_t l = laps >= 1 && laps <= AI_LAPS ? A.r[i].lap[laps - 1] : 0; return l ? l + (i < A.n ? A.v[i].delay : 0) : ~0u; }
/* our place among them */
static void riders_hud(ui_hud* h, float clock) {
    if (!A.all || !h->valid) return; static unsigned gone; static char who[2][48];
    if (RP.on == 2 && T.back) { h->riders = A.all + 1; h->place = 1 + A.ahead; if (format() == SERIES_ELIMINATOR) { h->mode = 5; h->left = A.all + 1; for (int i = 0; i < A.all; i++) h->left -= gone_by(i, (uint32_t)clock); h->gone_events = gone; memcpy(h->gone_text, who, sizeof who); } return; } /* only looked at: what is over by now stays decided */
    if (format() == SERIES_ELIMINATOR) { eliminate(h, (uint32_t)clock); gone = h->gone_events; memcpy(who, h->gone_text, sizeof who); return; } if (format() == SERIES_SECTION) { sections(h, (uint32_t)clock); return; } if (format() == SERIES_FREESTYLE) { h->riders = A.all + 1; return; }
    if (g_online && A.mine) { A.finish = 1; for (int i = 0; i < A.n; i++) A.finish += ai_home(i, h->num_laps) < A.mine; } if (!A.mine && h->num_laps > 0 && h->laps_done >= h->num_laps) { A.mine = (uint32_t)clock; A.finish = 1; for (int i = 0; i < A.all; i++) A.finish += ai_home(i, h->num_laps) < A.mine; say("we finish %d of %d after %.2f s", A.finish, A.all + 1, A.mine / 60.0f); }
    h->place = A.mine ? A.finish : 1 + A.ahead; h->riders = A.all + 1;
}
static void ai_time(char* o, float s) { if (s <= 0 || s > 5999) { snprintf(o, 16, "--:--.--"); return; } const unsigned c = (unsigned)(s * 100 + 0.5f); snprintf(o, 16, "%02u:%02u.%02u", c / 6000 % 100, c / 100 % 60, c % 100); }
/* the results' table with them in it: TOTAL, PENALTY, BEST LAP */
static void riders_results(ui_results* r, int laps) {
    if (!A.all || r->rows < 1 || format_results(r, laps)) return; ui_results o = *r; o.rows = 0; int used[FIELD] = {0}, placed = 0;
    while (o.rows < UI_RESULT_ROWS) {
        int k = -1; for (int i = 0; i < A.all; i++) if (!used[i] && ai_home(i, laps) != ~0u && (k < 0 || ai_home(i, laps) < ai_home(k, laps))) k = i; if (k < 0 && placed) break;
        if (!placed && (k < 0 || A.mine <= ai_home(k, laps))) { o.row[o.rows] = r->row[0]; if (g_online) snprintf(o.row[o.rows].name, sizeof o.row[0].name, "%s", net_name()); placed = 1; }
        else { memset(&o.row[o.rows], 0, sizeof o.row[0]); snprintf(o.row[o.rows].name, sizeof o.row[0].name, "%s", A.r[k].name); ai_time(o.row[o.rows].cell[0], ai_home(k, laps) / 60.0f); memcpy(o.row[o.rows].cell[1], r->row[0].cell[1][0] ? "00:00.00" : "", r->row[0].cell[1][0] ? 9 : 1); ai_time(o.row[o.rows].cell[2], A.r[k].best[laps - 1]); used[k] = 1; }
        o.row[o.rows].index = r->row[0].index + o.rows; o.rows++;
    }
    *r = o;
}
/* ---- a career series' races, one after another (career_single.c, career_moto.c, career_heat.c) ---- */
static volatile int g_failed_run; /* an Outrun whose time ran out */
static struct { int next, place; } g_series; /* next: 0 the series is over, 1 there is another race, 2 we are out */
static int moto_points(int place) { static const int top[4] = {25, 22, 20, 18}; return place < 4 ? top[place] : 20 - place; }
/* the race is over: what it means. A moto's points by the riders' names, which are the same in both, in alphabetical order after ours */
static void career_over(int laps, const char* me) {
    ev_choice* e = &g_choice.ev; if (!e->series) return; const int place = g_script_place ? g_script_place - 1 : A.finish ? A.finish - 1 : A.all; g_series.place = place; g_series.next = 0; if (e->format == SERIES_OUTRUN) { g_series.place = g_script_place ? g_script_place - 1 : 0; g_series.next = g_failed_run && !g_script_place ? 2 : 0; say("outrun: %s", g_series.next ? "caught" : "won"); return; } if (!A.all) { g_series.next = 2; return; } /* nobody to beat: it does not count */
    if (e->format == SERIES_HEAT) {
        if (e->round == ROUND_FIRST) { g_series.next = place < 11 ? 1 : 2; e->round = place < 5 ? ROUND_LAST : place < 11 ? ROUND_LCQ : ROUND_FIRST; }
        else if (e->round == ROUND_LCQ) { g_series.next = place < 2 ? 1 : 2; e->round = place < 2 ? ROUND_LAST : ROUND_FIRST; }
        else e->round = ROUND_FIRST;
    } else if (e->format == SERIES_MOTO) {
        int points[FIELD + 1], key[FIELD + 1] = {0}; points[0] = moto_points(place);
        for (int i = 0; i < A.all; i++) {
            const uint32_t t = ai_home(i, laps); int p = t > A.mine; key[i + 1] = 1; for (int k = 0; k < A.all; k++) if (k != i) { const uint32_t u = ai_home(k, laps); p += u < t || (u == t && k < i); key[i + 1] += strcmp(A.r[k].name, A.r[i].name) < 0; } points[i + 1] = moto_points(p);
        }
        if (e->round == ROUND_FIRST) { for (int i = 0; i <= A.all; i++) e->points[key[i]] = points[i]; e->round = ROUND_LAST; g_series.next = 1; }
        else { /* both added up; of two with as many, the one better in this moto */
            static ui_results r; memset(&r, 0, sizeof r); r.ready = 1; r.columns = 3; strcpy(r.title[0], "STR_RESULTS_MOTO1"); strcpy(r.title[1], "STR_RESULTS_MOTO2"); strcpy(r.title[2], "STR_RESULTS_TOTAL"); int used = 0;
            for (; r.rows <= A.all; r.rows++) {
                int b = -1; for (int i = 0; i <= A.all; i++) if (!(used >> i & 1)) { const int x = e->points[key[i]] + points[i], y = b < 0 ? -1 : e->points[key[b]] + points[b]; if (x > y || (x == y && points[i] > points[b])) b = i; } used |= 1 << b;
                r.row[r.rows].index = r.rows; r.row[r.rows].local = !b; snprintf(r.row[r.rows].name, sizeof r.row[0].name, "%s", b ? A.r[b - 1].name : me); if (!b) g_series.place = r.rows;
                snprintf(r.row[r.rows].cell[0], 16, "%d", e->points[key[b]]); snprintf(r.row[r.rows].cell[1], 16, "%d", points[b]); snprintf(r.row[r.rows].cell[2], 16, "%d", e->points[key[b]] + points[b]);
            }
            ui_results_then(&r); e->round = ROUND_FIRST;
        }
    }
    if (g_series.next == 1) ui_no_restart();
    say("series %d: place %d, %s", e->series, g_series.place + 1, g_series.next == 1 ? "another race" : g_series.next ? "out" : "over");
}
/* the menus take it from here: the series won something (or nothing: 0) */
static void career_leave(int won) { FILE* f = fopen(DIR "career_won", "w"); if (f) { fprintf(f, "%d %d\n", won ? g_choice.ev.series : 0, g_series.place); fclose(f); } }
