#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>
#include "rpl.h"
#include "rx_replay_api.h"
#include "rx_mem.h"
int rx_vita_seed(uint32_t); int rx_session_skip_scenario(struct rx_session*); int rx_session_set_vehicle(struct rx_session*, int, int); int rx_session_bump(struct rx_session*, const float*, int); int rx_vita_left(struct rx_session*, int, int);
extern int rx_trim, rx_trim_early, rx_vita_mode, rx_vita_others, rx_vita_forest;
#define FAIL(...) return snprintf(r->error, sizeof r->error, __VA_ARGS__), 1
int rpl_read(rpl* r, const char* path) {
    memset(r, 0, sizeof *r); FILE* f = fopen(path, "rb"); if (!f) FAIL("%s cannot be opened", path);
    if (fread(&r->h, sizeof r->h, 1, f) != 1 || r->h.magic != REPLAY_MAGIC) { fclose(f); FAIL("this is not a replay"); }
    rx_vita_forest = r->h.build < 11; /* until test 19 the trees nobody saw were solid */
    if (r->h.build < 10 || r->h.build > REPLAY_BUILD) { fclose(f); FAIL("the replay is from build %u of the game, this app plays build %u", r->h.build, REPLAY_BUILD); }
    /* it came over the network: no number in it is believed before it is checked */
    if (r->h.packed > 8u << 20 || r->h.raw > 32u << 20 || r->h.raw < sizeof(choice_file)) { fclose(f); FAIL("the replay is damaged (sizes)"); }
    uint8_t* z = malloc(r->h.packed + 1); r->all = malloc(r->h.raw + 1); uLongf got = r->h.raw;
    const int ok = z && r->all && fread(z, 1, r->h.packed, f) == r->h.packed && uncompress(r->all, &got, z, r->h.packed) == Z_OK && got == r->h.raw; fclose(f); free(z); if (!ok) FAIL("the replay is damaged");
    memcpy(&r->choice, r->all, sizeof r->choice); const uint64_t n = r->choice.ncells; if (r->choice.magic != CHOICE_MAGIC || r->choice.ncells < 0 || sizeof(choice_file) + n * sizeof(rx_profile_cell) + r->h.stream + (uint64_t)r->h.notes * sizeof(rp_note) != got) FAIL("the replay is damaged (parts)");
    choice_file* c = &r->choice;
    #define END(a) a[sizeof a - 1] = 0
    END(c->ev.activity); END(c->ev.level); END(c->ev.duration_type); END(c->ev.challenge); END(c->title); END(c->place); END(c->duration); for (int i = 0; i < 3; i++) END(c->poster[i]); END(r->h.title); END(r->h.place_name); END(r->h.activity); END(r->h.level); END(r->h.result);
    for (int k = 0; k < 2; k++) for (const char* q = k ? c->ev.level : c->ev.activity; *q; q++) if (!isalnum((unsigned char)*q) && !strchr("_-. ", *q)) FAIL("the replay is damaged (its track)"); /* they become file names */
    if (c->look.ngear > 12 || c->nparts > 32 || r->h.riders < 0 || r->h.riders > 6) FAIL("the replay is damaged (its rider)"); memcpy(r->all, c, sizeof *c);
    r->cells = (void*)(r->all + sizeof(choice_file)); r->in = (void*)(r->cells + n); r->note = (void*)(r->in + r->h.stream); return 0;
}
/* for render.c, whose own types these are too: the head, and all that was packed */
const char* rpl_load(const char* path, void* head, uint8_t** all) { static rpl r; if (rpl_read(&r, path)) return r.error; memcpy(head, &r.h, sizeof r.h); *all = r.all; return NULL; }
static void confirm(rpl* r) { for (int i = 0; i < 16; i++) { rx_replay_request q; memset(&q, 0, sizeof q); q.size = sizeof q; q.version = RX_REPLAY_API_VERSION; if (rx_session_replay_next(r->s, r->host, &q) || rx_session_replay_ack(r->s, r->host, &q, RX_REPLAY_APPLIED) || rx_session_replay_ack(r->s, r->host, &q, RX_REPLAY_PAINTED)) return; } }
/* The Vita's processor takes numbers too small for a normal float as 0, and the core notices: a particle file's version, the integer 1, is compared as a float (build_particle.c), so
 * there no particle ever starts, and each one that does draws 17 of the riding's random numbers. The same mode here, on the thread that rides, or the race goes another way */
void as_the_vita(void) {
#if defined(__aarch64__)
    uint64_t m; __asm__ volatile("mrs %0, fpcr" : "=r"(m)); m |= 3u << 24; __asm__ volatile("msr fpcr, %0" ::"r"(m)); /* FZ, DN */
#elif defined(__x86_64__)
    uint32_t m; __asm__ volatile("stmxcsr %0" : "=m"(m)); m |= 0x8040; __asm__ volatile("ldmxcsr %0" ::"m"(m)); /* flush to zero, denormals are zero */
#else
#error "say here how this processor takes denormal floats as 0"
#endif
}
/* The game's own random numbers go on as if n more of them had been drawn, or fewer (render.c, drawn) */
void drawn_more(int n) { uint32_t s = U32(0, 0x009cb860); for (; n > 0; n--) s = s * 0x41c64e6du + 0x3039u; for (; n < 0; n++) s = (s - 0x3039u) * 0xeeb9eb65u; SU32(0, 0x009cb860, s); }
int rpl_start(rpl* r, const char* game, int others) {
    as_the_vita(); setenv("RX_JOB_THREADS", "0", 1);
    const ev_choice* c = &r->choice.ev; struct rx_session* s = r->s = rx_session_create(game); if (!s) FAIL("no session: %s", rx_session_last_error(NULL)); rx_event_spec ev; rx_session_event_default(&ev);
    snprintf(ev.location, sizeof ev.location, "%s", c->level); snprintf(ev.event_type, sizeof ev.event_type, "%s", c->activity); snprintf(ev.duration_type, sizeof ev.duration_type, "%s", c->duration_type);
    ev.event_type_id = c->type_id; ev.location_id = c->location_id; ev.track_id = c->track_id; ev.duration = c->duration; ev.vehicle_class = c->vehicle_class; ev.riders = 1; ev.ai_difficulty = 0;
    rx_vita_seed(r->h.seed); if (r->choice.ncells && rx_session_profile_import(s, r->cells, r->choice.ncells)) fprintf(stderr, "profile not taken: %s\n", rx_session_last_error(s));
    if (c->equip && rx_session_set_vehicle(s, c->vehicle_owner, c->vehicle_id)) fprintf(stderr, "vehicle not set\n");
    if (rx_session_replay_begin_event(s, &r->host)) fprintf(stderr, "no replay host\n");
    const int f = c->series ? c->format : SERIES_SINGLE; rx_vita_mode = f == SERIES_ELIMINATOR ? 5 : f == SERIES_OVERTAKE ? 6 : f == SERIES_OUTRUN ? 8 : 0; rx_vita_others = rx_vita_mode ? others : 0;
    if (rx_session_event_load(s, &ev)) FAIL("event: %s", rx_session_last_error(s)); rx_trim = 21; rx_trim_early = 17 | 32; static rx_camera cam;
    for (int i = 0; i < 4000; i++) { const int st = rx_session_get_state(s); if (st == RX_SESSION_RACING || (st == RX_SESSION_COUNTDOWN && !rx_session_camera(s, &cam))) return 0; confirm(r); if (rx_session_advance_dt(s, 1 / 60.0f)) FAIL("start: %s", rx_session_last_error(s)); }
    FAIL("the event never stood ready");
}
static void get(rpl* r, void* d, uint32_t n) { if (r->at + n > r->h.stream) { memset(d, 0, n); r->at = r->h.stream; return; } memcpy(d, r->in + r->at, n); r->at += n; }
int rpl_step(rpl* r) {
    if (r->at >= r->h.stream) return 0; struct rx_session* s = r->s; uint8_t f; static rx_bike_state b; float at[3] = {0}; if (!rx_session_bike(s, &b)) memcpy(at, b.position[0], 12);
    get(r, &f, 1); if (f & RP_DT) get(r, &r->dt, 4); if (f & RP_PAD) get(r, &r->pad, sizeof r->pad);
    float dv[3]; int32_t crash, v[2], cam;
    if (f & RP_BUMP) get(r, dv, 12), get(r, &crash, 4), rx_session_bump(s, dv, crash);
    if (f & RP_LEFT) get(r, v, 8), rx_vita_left(s, v[0], v[1]);
    if (f & RP_CAMERA) get(r, &cam, 4), rx_session_set_driving_camera(s, cam - 1);
    if (f & RP_CHECK) { float p[3]; get(r, p, 12); r->checks++; if (getenv("SHOW")) printf("step %u: here %.5f %.5f %.5f, there %.5f %.5f %.5f\n", r->step, at[0], at[1], at[2], p[0], p[1], p[2]); if (memcmp(p, at, 12)) { const float d = sqrtf((p[0] - at[0]) * (p[0] - at[0]) + (p[1] - at[1]) * (p[1] - at[1]) + (p[2] - at[2]) * (p[2] - at[2])); if (!r->wrong++) r->first_wrong = r->step; if (!(d <= r->worst)) r->worst = d; } }
    if (f & RP_SKIP) rx_session_skip_scenario(s);
    rx_pad pad[4]; memset(pad, 0, sizeof pad); pad[0] = r->pad; rx_session_set_input(s, NULL, pad, 1); confirm(r); if (rx_session_advance_dt(s, r->dt)) { snprintf(r->error, sizeof r->error, "step %u: %s", r->step, rx_session_last_error(s)); return -1; }
    r->step++; r->time += r->dt; return 1;
}
