/* record <Activity/LEVEL[/track]> <skill> <riders> <out.ai> [class] [laps, and AI_MAGIC_FIELD]: one race of the game's computer riders with a rider of its own that follows the race line; see app/pack.h */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "rx_api.h"
#include "rx_mem.h"
#include "crt.h"
#include "rx_replay_api.h"
#include "rx_mode_results.h"
extern int rx_vita_mode, rx_vita_others, rx_vita_rival; int rx_vita_sections(struct rx_session* s, int slot, float* out, int max);
#include <zlib.h>
#include "events.h"
#include "fmt_db.h"
const char* rider_name(int id);
#include "../app/pack.h"
#include "../app/along.h"
#define MAXR 16
#ifndef PACK /* how hard zlib tries: 7 takes a seventh of the time of 9, for a hundredth more bytes */
#define PACK 9
#endif
static uint64_t g_replay;
static void confirm(struct rx_session* s) { for (int i = 0; g_replay && i < 16; i++) { rx_replay_request r; memset(&r, 0, sizeof r); r.size = sizeof r; r.version = RX_REPLAY_API_VERSION; if (rx_session_replay_next(s, g_replay, &r) || rx_session_replay_ack(s, g_replay, &r, RX_REPLAY_APPLIED) || rx_session_replay_ack(s, g_replay, &r, RX_REPLAY_PAINTED)) return; } }
static void self_ride(struct rx_session* s, rx_pad* pad, long tick) {
    static float line[4096 * 3], at[96 * 16], was[2]; static int stuck, resetting; static int16_t steer; static uint8_t gas = 255;
    if (tick % 4 == 0 && rx_session_bike_pose(s, at, 96) > 0) {
        const int n = rx_session_race_line(s, line, 4096);
        for (int i = 0; i < n; i++) {
            const float dx = line[3 * i] - at[12], dz = line[3 * i + 2] - at[14]; if (dx * dx + dz * dz < 1600) continue;
            const float turn = atan2f(dx * at[0] + dz * at[2], dx * at[8] + dz * at[10]), x = turn * 45000; steer = x > 32000 ? 32000 : x < -32000 ? -32000 : x; gas = fabsf(turn) < 0.4f ? 230 : 110; break;
        }
        if (tick % 360 == 0) { const float dx = at[12] - was[0], dz = at[14] - was[1]; stuck = rx_session_get_state(s) == RX_SESSION_RACING && dx * dx + dz * dz < 64; if (stuck) resetting = 30; was[0] = at[12]; was[1] = at[14]; }
    }
    pad->lx = steer; pad->right_trigger = gas; if (resetting) resetting--, pad->buttons |= 0x20;
}
/* the look, as ui/models.c orders it */
static void choice(const rx_appearance* a, body_choice* o) {
    memset(o, 0, sizeof *o); o->vehicle = body_vehicle(a->vehicle_model_id, a->part_ids, a->part_count); static const int order[] = {3, 1, 2, 4, 9, 11}; int type[16], skin = -1; gar_item it;
    for (int i = 0; i < a->gear_count; i++) { type[i] = events_gear(a->gear_ids[i], &it) ? it.type : -1; if (type[i] == 10) skin = a->gear_ids[i]; }
    for (int k = 0; k < 6; k++) for (int i = 0; i < a->gear_count; i++) if (type[i] == order[k] && o->ngear < 12) { const uint32_t g = body_gear(a->gear_ids[i], skin); if (k == 1) o->helmet = g; if (k == 2) o->goggles = g; o->gear[o->ngear++] = g; }
}
/* the nodes the simpler models hang on */
static uint8_t* B; static body_head* BH;
static int used(uint32_t key, int rider, uint8_t mark[96]) {
    const body_piece* p = (void*)(B + sizeof *BH + BH->ntex * sizeof(body_tex)); const body_set* s = (void*)(p + BH->npiece); const uint32_t* l = (void*)(s + BH->nset); int found = 0;
    for (uint32_t i = 0; i < BH->nset; i++) if (s[i].key == key && s[i].rider == rider && s[i].level) { found = 1; for (uint32_t k = 0; k < s[i].n; k++) { const body_piece* q = &p[l[s[i].first + k]]; const int32_t* node = (void*)(B + q->bones); for (uint32_t j = 0; j < q->nbones; j++) if (node[j] >= 0 && node[j] < 96) mark[node[j]] = 1; } }
    return found;
}
static void quat(const float* m, float* q) {
    const float t = m[0] + m[5] + m[10]; float s;
    if (t > 0) s = sqrtf(t + 1) * 2, q[0] = s / 4, q[1] = (m[6] - m[9]) / s, q[2] = (m[8] - m[2]) / s, q[3] = (m[1] - m[4]) / s;
    else if (m[0] > m[5] && m[0] > m[10]) s = sqrtf(fmaxf(1 + m[0] - m[5] - m[10], 1e-9f)) * 2, q[0] = (m[6] - m[9]) / s, q[1] = s / 4, q[2] = (m[4] + m[1]) / s, q[3] = (m[8] + m[2]) / s;
    else if (m[5] > m[10]) s = sqrtf(fmaxf(1 + m[5] - m[0] - m[10], 1e-9f)) * 2, q[0] = (m[8] - m[2]) / s, q[1] = (m[4] + m[1]) / s, q[2] = s / 4, q[3] = (m[9] + m[6]) / s;
    else s = sqrtf(fmaxf(1 + m[10] - m[0] - m[5], 1e-9f)) * 2, q[0] = (m[1] - m[4]) / s, q[1] = (m[8] + m[2]) / s, q[2] = (m[9] + m[6]) / s, q[3] = s / 4;
}
int main(int c, char** v) { char** v0 = v;
    if (c < 5) return 1; const int skill = atoi(v[2]), field = atoi(v[3]); setenv("RX_JOB_THREADS", "0", 1); fmt_install* in = fmt_install_open(DATA_DIR "/game"); ev_choice e; if (!in || !events_load(in) || !events_parse(v[1], &e)) return printf("%s: no such event\n", v[1]), 1;
    { FILE* f = fopen(DATA_DIR "/packs/bodies.pack", "rb"); fseek(f, 0, SEEK_END); const long n = ftell(f); rewind(f); B = malloc(n); fread(B, 1, n, f); fclose(f); BH = (void*)B; }
    struct rx_session* s = rx_session_create(DATA_DIR "/game"); if (getenv("RX_SEED")) { /* another race of the same riders: the original seeds its random numbers with the computer's clock (Engine::Startup) */
        const uint32_t seed = atoi(getenv("RX_SEED")); SU32(0, 0x009cb860, seed); SU32(crt_ptd(), 0x14, seed); } rx_event_spec ev; rx_session_event_default(&ev);
    snprintf(ev.location, sizeof ev.location, "%s", e.level); snprintf(ev.event_type, sizeof ev.event_type, "%s", e.activity); snprintf(ev.duration_type, sizeof ev.duration_type, "%s", e.duration_type);
    ev.event_type_id = e.type_id; ev.location_id = e.location_id; ev.track_id = e.track_id; ev.duration = e.duration; ev.vehicle_class = c > 5 ? atoi(v[5]) : e.vehicle_class; if (!ev.duration_type[0]) strcpy(ev.duration_type, "Laps"); ev.riders = field + 1; ev.ai_difficulty = skill; if (getenv("RX_MODE")) rx_vita_mode = atoi(getenv("RX_MODE")); if (getenv("RX_RIVAL")) rx_vita_rival = atoi(getenv("RX_RIVAL")); const int whole = c > 6, jam = !strcmp(e.activity, "Freestyle"), sections = !strcmp(e.activity, "SectionRace"); if (whole) ev.duration = e.duration = atoi(v[6]);
    rx_session_replay_begin_event(s, &g_replay); if (rx_session_event_load(s, &ev)) return printf("%s FAIL load: %s\n", v[1], rx_session_last_error(s)), 1;
    ai_head H = {AI_MAGIC, 0, 0, e.duration}; static ai_rider R[MAXR]; static int16_t* data[MAXR]; static float (*at)[MAXR][2][3]; static size_t cap; static float m[2 * 96 * 16]; int bad = 0; float err = 0;
    extern int rx_trim, rx_trim_early; rx_trim = getenv("RX_TRIM") ? atoi(getenv("RX_TRIM")) : 20; /* 1 changes how computer riders ride; 4 and 16 leave the recording byte for byte the same */ rx_trim_early = rx_trim & 17;
    int warm = 0; while (rx_session_get_state(s) != RX_SESSION_RACING && warm++ < 4000) { confirm(s); if (warm == 200) { int rx_session_skip_scenario(struct rx_session*); rx_session_skip_scenario(s); } if (rx_session_advance_dt(s, 1 / 60.0f)) return printf("%s FAIL start: %s\n", v[1], rx_session_last_error(s)), 1; }
    if (getenv("RX_SEED_RACE")) { const uint32_t seed = atoi(getenv("RX_SEED_RACE")); SU32(0, 0x009cb860, seed); SU32(crt_ptd(), 0x14, seed); } /* the same riders, another race */
    for (int i = 0; i < field; i++) {
        rx_appearance a; if (rx_session_appearance(s, i + 1, &a)) break; ai_rider* r = &R[H.riders]; choice(&a, &r->look); snprintf(r->name, sizeof r->name, "%s", a.name);
        uint8_t mark[2][96]; memset(mark, 0, sizeof mark); bad += !used(r->look.vehicle, 0, mark[0]); for (uint32_t g = 0; g < r->look.ngear; g++) bad += !used(r->look.gear[g], 1, mark[1]);
        for (int k = 0; k < 96; k++) { if (mark[0][k]) r->node[0][r->nb++] = k; if (mark[1][k]) r->node[1][r->nr++] = k; } snprintf(r->name, sizeof r->name, "%s", rider_name(a.owner_rider_id)); fprintf(stdout, "%s%s", i ? ", " : "", r->name); H.riders++;
    }
    rx_session_bike_pose(s, m, 96); memcpy(H.start, m + 12, 12); int after = 0, led = 0, laps = 0; ai_note* note = NULL; uint32_t notes = 0, room = 0; static ai_judged J[MAXR]; static rx_driver_result all[64]; uint32_t t = 0;
    for (; t < 60 * 60 * (whole ? 30 : 12); t++) {
        if (t % 6 == 0 && !jam) {
            if (H.frames == cap) { cap = cap ? 2 * cap : 2048; at = realloc(at, cap * sizeof *at); for (uint32_t i = 0; i < H.riders; i++) data[i] = realloc(data[i], cap * 14 * (R[i].nb + R[i].nr)); }
            for (uint32_t i = 0; i < H.riders; i++) {
                ai_rider* r = &R[i]; const int c = 7 * (r->nb + r->nr); int16_t* q = data[i] + (size_t)H.frames * c; const int16_t* old = H.frames ? q - c : NULL; const int nb = rx_session_bike_pose_slot(s, i + 1, m, 96), nr = rx_session_rider_pose_slot(s, i + 1, m + 96 * 16, 96);
                if ((nb <= 0 || nr <= 0) && old) { memcpy(q, old, c * 2); memcpy(at[H.frames][i], at[H.frames - 1][i], 24); continue; } float (*w)[3] = at[H.frames][i]; memcpy(w[0], m + 12, 12); memcpy(w[1], m + 96 * 16 + 12, 12);
                for (int part = 0; part < 2; part++) for (uint32_t k = 0; k < (part ? r->nr : r->nb); k++, q += 7) {
                    const float* x = m + part * 96 * 16 + r->node[part][k] * 16; float f[4], d = 0; quat(x, f); for (int j = 0; j < 4; j++) d += old ? f[j] * old[j] : 0; if (old) old += 7;
                    for (int j = 0; j < 4; j++) q[j] = lrintf(fmaxf(-1, fminf(1, d < 0 ? -f[j] : f[j])) * 2047); for (int j = 0; j < 3; j++) { q[4 + j] = lrintf(fmaxf(-32767, fminf(32767, (x[12 + j] - w[part][j]) * 128))); err = fmaxf(err, fabsf(w[part][j] + q[4 + j] / 128.0f - x[12 + j])); }
                }
            }
            H.frames++;
        }
        if ((jam && t % 30 == 0) || sections) { /* what is judged, as it changes */
            static float had[MAXR][16], now[16]; static rx_mode_results v; memset(&v, 0, sizeof v); v.size = sizeof v; v.version = RX_MODE_RESULTS_VERSION; rx_session_mode_results(s, &v); if (jam && t > 60 * 60 * 6) return printf("%s FAIL: no scores\n", v0[1]), 1; if (jam) for (uint32_t i = 0; i < v.count; i++) if (v.rows[i].slot && v.rows[i].score > 0) after = 1; /* the rivals of a Freestyle only stand there: their scores come at the end (005639a0) */
            for (uint32_t i = 0; i < v.count; i++) { const int k = v.rows[i].slot - 1; if (k < 0 || k >= (int)H.riders) continue; int m = 1; if (jam) now[0] = v.rows[i].score, J[k].score = now[0], J[k].best = v.rows[i].has_best_trick ? v.rows[i].best_trick_score : 0, snprintf(J[k].trick, 48, "%s", v.rows[i].has_best_trick ? v.rows[i].best_trick : ""); else m = rx_vita_sections(s, k + 1, now, 16);
                for (int j = 0; j < m; j++) if (now[j] != had[k][j] && now[j] < 1e6f) { if (notes == room) note = realloc(note, (room = room ? 2 * room : 1024) * sizeof *note); note[notes++] = (ai_note){t, k, jam ? AI_SCORE : j, had[k][j] = now[j]}; } }
            if ((jam && after) || (sections && v.race_state >= 3)) break; } /* both last so many minutes */
        rx_race_state race; memset(&race, 0, sizeof race); if (!rx_session_race(s, &race) && race.valid) laps = race.num_laps; const int n = rx_session_standings(s, all, 64); uint32_t done = 0; if (jam || sections) laps = 0;
        for (int i = 0; i < n; i++) if (all[i].slot >= 1 && all[i].slot <= (int)H.riders) { ai_rider* r = &R[all[i].slot - 1]; for (int k = 0; k < all[i].laps_completed && k < AI_LAPS; k++) if (!r->lap[k]) r->lap[k] = t, r->best[k] = all[i].best_lap; if (laps > 0 && laps <= AI_LAPS && r->lap[laps - 1]) done++; }
        if (H.riders && done >= H.riders) after++; if (done) led++; if (after > 300 || led > 60 * 60 * (whole ? 5 : 1)) break; /* the last of a whole field may take that much longer */
        rx_pad pad[4]; memset(pad, 0, sizeof pad); self_ride(s, pad, t); rx_session_set_input(s, NULL, pad, 1); confirm(s); if (rx_session_advance_dt(s, 1 / 60.0f)) return printf("%s FAIL step %u: %s\n", v[1], t, rx_session_last_error(s)), 1;
    }
#define END(i) (laps > 0 && laps <= AI_LAPS ? R[i].lap[laps - 1] : jam ? 1000000 - (uint32_t)(J[i].score * 100) : sections ? 1 : 0)
    int P[MAXR]; uint32_t posed = H.riders; for (int i = 0; i < MAXR; i++) P[i] = i;
    if (whole) { /* who is drawn: spread over the finishing order, so that a few of them do too */
        int rank[MAXR], nr = 0, taken[MAXR] = {0}; for (uint32_t k = 0; k < H.riders; k++) { int b = -1; for (uint32_t i = 0; i < H.riders; i++) { if (taken[i]) continue; const uint32_t a = END(i) ? END(i) : ~0u, z = b < 0 ? 0 : END(b) ? END(b) : ~0u; if (b < 0 || a < z) b = i; } taken[b] = 1; rank[nr++] = b; }
        static const int first[] = {0, 5, 9, 2, 7, 3}; int n = 0; memset(taken, 0, sizeof taken); for (int k = 0; k < 6; k++) if (first[k] < nr) taken[P[n++] = rank[first[k]]] = 1; posed = jam ? 0 : n; for (int k = 0; k < nr; k++) if (!taken[rank[k]]) P[n++] = rank[k];
        static ai_rider old[MAXR]; memcpy(old, R, sizeof R); for (uint32_t i = 0; i < H.riders; i++) R[i] = old[P[i]]; static ai_judged oj[MAXR]; memcpy(oj, J, sizeof J); for (uint32_t i = 0; i < H.riders; i++) J[i] = oj[P[i]]; for (uint32_t k = 0; k < notes; k++) for (uint32_t i = 0; i < H.riders; i++) if (P[i] == note[k].rider) { note[k].rider = i; break; } H.magic = AI_MAGIC_FIELD;
    }
    int w = 0, fin = 0; H.laps = laps; for (uint32_t i = 0; i < H.riders; i++) { const uint32_t f = END(i); if (f) { fin++; if (!END(w) || f < END(w)) w = i; } }
    static float line[65535][3]; for (uint32_t f = 0; !jam && !sections && f < H.frames && H.points < 65535; f++) { if (END(w) && f * AI_STEP > END(w)) break; const float *p = at[f][P[w]][0], *q = H.points ? line[H.points - 1] : NULL; if (!q || (p[0] - q[0]) * (p[0] - q[0]) + (p[2] - q[2]) * (p[2] - q[2]) >= 64) memcpy(line[H.points++], p, 12); }
    uint16_t* along = malloc(H.frames * H.riders * 2 + 2); for (uint32_t i = 0; i < H.riders; i++) for (uint32_t f = 0, k = 0; f < H.frames; f++) along[f * H.riders + i] = k = ai_along(line, H.points, k, at[f][P[i]][0]);
    H.blocks = (H.frames + AI_BLOCK - 1) / AI_BLOCK; uint32_t* where = calloc(posed * (H.blocks + 1), 4); FILE* f = fopen(v[4], "wb"); fwrite(&H, sizeof H, 1, f); if (whole) fwrite(&posed, 4, 1, f); fwrite(R, sizeof *R, H.riders, f); fwrite(line, 12, H.points, f); fwrite(along, 2, H.frames * H.riders, f); const long index = ftell(f); fwrite(where, 4, posed * (H.blocks + 1), f);
    for (uint32_t i = 0; i < posed; i++) for (uint32_t b = 0; b <= H.blocks; b++) {
        where[i * (H.blocks + 1) + b] = ftell(f); if (b == H.blocks) break; const uint32_t f0 = b * AI_BLOCK, nf = H.frames - f0 < AI_BLOCK ? H.frames - f0 : AI_BLOCK, c = 7 * (R[i].nb + R[i].nr); uint8_t *raw = malloc(nf * (24 + 2 * c)), *o = raw, *z; uLongf nz = compressBound(nf * (24 + 2 * c)); z = malloc(nz);
        for (uint32_t k = 0; k < nf; k++, o += 24) memcpy(o, at[f0 + k][P[i]], 24);
        for (uint32_t j = 0; j < c; j++) { int16_t last = 0; for (uint32_t k = 0; k < nf; k++) { const int16_t x = data[P[i]][(f0 + k) * c + j]; const uint16_t d = x - last; last = x; o[j * nf + k] = d; o[(c + j) * nf + k] = d >> 8; } }
        compress2(z, &nz, raw, nf * (24 + 2 * c), PACK); fwrite(z, 1, nz, f); free(raw); free(z);
    }
    if (notes || jam) { const uint32_t tail[2] = {notes, AI_MAGIC_NOTES}; fwrite(note, sizeof *note, notes, f); fwrite(J, sizeof *J, H.riders, f); fwrite(tail, 4, 2, f); }
    const long total = ftell(f); fseek(f, index, SEEK_SET); fwrite(where, 4, posed * (H.blocks + 1), f); fclose(f);
    printf(" | %s skill %d: class %d, %d laps, %u riders, %d finished, first %.1f s, %u frames, %.1f MB, nodes %u+%u, %d looks missing, %u points, error %.3f, %u notes\n", v[1], skill, ev.vehicle_class, laps, H.riders, fin, END(w) / 60.0, H.frames, total / 1048576.0, R[0].nb, R[0].nr, bad, H.points, err, notes); return fin < 1 || bad;
}
