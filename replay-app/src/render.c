/* A saved replay as pictures: render <packs> <file.rpl> [options] > pictures
 * The game's own program (app/main.c and all it includes) is compiled in here against vita/, and takes the race through the same core. It draws each picture itself, so they are the game's.
 * Out come raw pictures on the standard output (4 bytes a point, lowest row first), the sound in a file (44.1 kHz, 16 bit, stereo), and on the standard error lines beginning with "@". */
#define main vita_main
#include "main.c" /* app/, without its lines for the Vita's processor (build.sh) */
#undef main
#undef fopen
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#else
#include <unistd.h>
#endif
const char* rpl_load(const char* path, void* head, uint8_t** all); void as_the_vita(void); void drawn_more(int n); void text_of(const char* key, char* out, size_t n);
#define STOP(...) return fprintf(stderr, "@error "), fprintf(stderr, __VA_ARGS__), fputc('\n', stderr), fflush(stderr), 1
/* a rider's recording is read ahead by a thread of its own on the Vita; here before each picture */
static void rivals_read(float clock) { for (int i = 0; i < A.n; i++) { int f = (int)(fmaxf(clock - A.v[i].delay, 0) / AI_STEP); if (f > (int)A.h.frames - 2) f = A.h.frames - 2; if (f < 0) f = 0; ai_unpack(i, f / AI_BLOCK); ai_unpack(i, f / AI_BLOCK + 1); } }
/* While the bikes rev at the start line the core draws random numbers each time a rev's sound is over (rx_session_vehicle_audio_finished). On the Vita that hangs on the thread that mixes and on whether there is sound at all;
 * the replay does not say it, and with a number more or less the race goes another way. So the sound always runs here, wanted or not, and where a race differs even so the app looks for what it was (app.py, find):
 * --mute: the Vita's sound was off, no rev is ever over; --draw 512:2,888:-1: two numbers more after step 512, one less after step 888 */
static int never(struct rx_session* s, int32_t slot) { return 0; }
static struct { int n, k, at[32], more[32]; } drawn;
static void picture(shot* o, float dt, int hud) { /* as main() draws one */
    o = tape_show(o); memcpy(g_eye, o->cam.position, 12); float vp[16]; view_projection(&o->cam, vp); rivals_read(o->clock); begin_picture();
    ground_draw(vp, g_eye); g_headless = o->inside; body_draw(&g_me, o->bike, o->nb, o->rider, o->nr, vp); g_headless = 0; if (o->state == RX_SESSION_COUNTDOWN || o->state == RX_SESSION_RACING) riders_pose(o, vp), riders_draw(vp);
    scenery_draw(o->live, o->nl, vp); if (o->nb) extras_draw(o->bike[0], o->b.velocity, o->roost, dt, vp); riders_shade(vp); see_through_draw();
    N.prog = o->hud.laps_done << 16 | A.me; riders_hud(&o->hud, o->clock); /* the display: race_ui() without its pages and replay_ui() without its controls */
    if (o->fade[3] > 0.004f) { pack_vert* v = gfx_room(1); if (v) { uint32_t c = 0; for (int k = 0; k < 4; k++) c |= (uint32_t)(fminf(fmaxf(o->fade[k], 0), 1) * 255) << 8 * k; for (int i = 0; i < 4; i++) { const pack_vert q = {{(i == 1 || i == 2) * 1280, (i > 1) * 720, 0}, {0, 0}, c}; v[i] = q; } gfx_flat(); sceGxmSetFragmentProgram(g_ctx, g_fshade); draw(1, FLAT, v, g_quad_i, 6); } }
    if (hud && g_ui) { if (!o->hud.valid || (o->hud.state >= 1 && o->hud.state < 4)) ui_hud_draw(&o->hud, dt); if (o->intro) ui_intro_draw(dt); else ui_intro_hide(); }
    end_picture();
}
/* the pictures go out on a thread of their own: the next one is drawn while ffmpeg takes this one */
enum { LINE = 6 };
static struct { FILE* to; size_t size; uint8_t* at[LINE]; unsigned in, out; int end, bad; pthread_mutex_t m; pthread_cond_t more, less; pthread_t id; } line = {.m = PTHREAD_MUTEX_INITIALIZER, .more = PTHREAD_COND_INITIALIZER, .less = PTHREAD_COND_INITIALIZER};
static void* line_go(void* x) {
    pthread_mutex_lock(&line.m);
    for (;;) { while (line.in == line.out && !line.end) pthread_cond_wait(&line.more, &line.m); if (line.in == line.out) break; const uint8_t* p = line.at[line.out % LINE]; pthread_mutex_unlock(&line.m); const int bad = fwrite(p, 1, line.size, line.to) != line.size; pthread_mutex_lock(&line.m); line.bad |= bad; line.out++; pthread_cond_signal(&line.less); }
    pthread_mutex_unlock(&line.m); return NULL;
}
static int line_open(FILE* to, size_t size) { line.to = to; line.size = size; setvbuf(to, NULL, _IONBF, 0); for (int i = 0; i < LINE; i++) if (!(line.at[i] = malloc(size))) return 0; return !pthread_create(&line.id, NULL, line_go, NULL); }
static int line_put(const uint8_t* p) { /* 0: they cannot be written */
    pthread_mutex_lock(&line.m); while (line.in - line.out == LINE && !line.bad) pthread_cond_wait(&line.less, &line.m); const int bad = line.bad; pthread_mutex_unlock(&line.m); if (bad) return 0;
    memcpy(line.at[line.in % LINE], p, line.size); pthread_mutex_lock(&line.m); line.in++; pthread_cond_signal(&line.more); pthread_mutex_unlock(&line.m); return 1;
}
static int line_close(void) { pthread_mutex_lock(&line.m); line.end = 1; pthread_cond_signal(&line.more); pthread_mutex_unlock(&line.m); pthread_join(line.id, NULL); return !line.bad && !fclose(line.to); }
int main(int argc, char** argv) {
    int w = 1920, h = 1088, many = 4, hud = 1, only_a = 0, only_b = 1 << 30; int info = 0, dry = 0, mute = 0, nv12 = 0; const char* sound = NULL; if (argc < 3) STOP("render <packs> <file.rpl> [--size 1920x1088] [--samples 4] [--no-hud] [--camera 0..4] [--sound file] [--from s] [--to s] [--nv12] [--mute] [--draw step:more,...] [--dry]");
    for (int i = 3; i < argc; i++) {
        const char *a = argv[i], *v = i + 1 < argc ? argv[i + 1] : ""; if (!strcmp(a, "--no-hud")) { hud = 0; continue; } if (!strcmp(a, "--info")) { info = 1; continue; } if (!strcmp(a, "--dry")) { dry = 1; continue; } if (!strcmp(a, "--mute")) { mute = 1; continue; } if (!strcmp(a, "--nv12")) { nv12 = 1; continue; } i++;
        if (!strcmp(a, "--size")) { if (sscanf(v, "%dx%d", &w, &h) != 2 || w < 64 || h < 64 || w > 7680 || h > 4352) STOP("a size like 1920x1088"); } else if (!strcmp(a, "--samples")) many = atoi(v); else if (!strcmp(a, "--camera")) { T.cam = atoi(v); if (T.cam < 0 || T.cam > 4) T.cam = 0; } else if (!strcmp(a, "--sound")) sound = v; else if (!strcmp(a, "--draw")) { for (const char* q = v; drawn.n < 32 && sscanf(q, "%d:%d", &drawn.at[drawn.n], &drawn.more[drawn.n]) == 2; q += *q == ',') drawn.n++, q += strcspn(q, ","); } else if (!strcmp(a, "--from")) only_a = 60 * atof(v); else if (!strcmp(a, "--to")) only_b = 60 * atof(v); else STOP("what is %s?", a);
    }
    /* the pictures have the real standard output for themselves: the core and the game may print */
    fflush(stdout); FILE* out = fdopen(dup(1), "wb"); dup2(2, 1); if (!out) STOP("no output");
#ifdef _WIN32
    _setmode(_fileno(out), _O_BINARY);
#endif
    snprintf(vita_data, sizeof vita_data, "%s", argv[1]); vita_talk = getenv("TALK") != NULL; vita_now = 1; as_the_vita(); setenv("RX_JOB_THREADS", "0", 1);
    uint8_t* all; const char* why = rpl_load(argv[2], &RP.h, &all); if (why) STOP("%s", why); memcpy(&g_choice, all, sizeof g_choice); g_cells = (void*)(all + sizeof g_choice);
    RP.choice = g_choice; RP.all = all; RP.in = all + sizeof g_choice + g_choice.ncells * sizeof *g_cells; RP.size = RP.h.stream; RP.nnotes = RP.h.notes; RP.note = malloc(RP.nnotes * sizeof(rp_note) + 1); memcpy(RP.note, RP.in + RP.size, RP.nnotes * sizeof(rp_note)); RP.on = 2; g_set.riders = RP.h.riders; T.total = replay_length();
    if (info) { g_ui = ui_load_race(&g_choice); char a[96], b[96], c[96]; text_of(RP.h.title, a, sizeof a); text_of(RP.h.place_name, b, sizeof b); text_of(RP.h.result, c, sizeof c); fprintf(stderr, "@info %s\t%s\t%s\t%.1f\t%d\n", a, b, c, T.total, g_ui); return 0; }
    if (!dry && !vita_open(w, h, many)) STOP("%s", vita_why); if (!dry && nv12 && !vita_nv12()) STOP("the graphics chip cannot make the pictures (%s)", vita_why); g_set.limit = 0; g_set.hud = !hud;
    /* main()'s order */
    vita2d_set_clear_color(0xff000000); const int heard_too = sound_open(DIR "sound/", &g_set.sound); /* also when nobody wants to hear it: see drawn */ if (sound && !heard_too) { fprintf(stderr, "@note no sound: its files are missing\n"); sound = NULL; }
    static track_art track; if (!dry) {
    if (!programs() || !room_setup()) STOP("%s", vita_why[0] ? vita_why : "no drawing programs"); g_ui = ui_load_race(&g_choice);
    gfx_parts(g_choice.look.vehicle, g_choice.model, g_choice.part, g_choice.nparts < 0 ? 0 : g_choice.nparts); if (!body_load(&g_me, &g_choice.look, 0, &g_vram)) fprintf(stderr, "@note no bike or rider to draw\n");
    riders_open(&g_choice.ev); if (!pack_open(track_path(), &track, &g_vram, &g_ram, 0)) STOP("the art of this track is not here (%s)", track_path() + sizeof DIR - 1); if (!extras_setup()) STOP("no memory"); art_use(&track); vita2d_set_clear_color(0xffd0b090); }
    else riders_open(&g_choice.ev); /* the computer riders can be run into: without them the race goes another way */
    /* game()'s */
    char game[1100]; snprintf(game, sizeof game, "%s/game", vita_data); struct rx_session* s = rx_session_create(game); if (!s) STOP("the game's files: %s", rx_session_last_error(NULL)); rx_event_spec ev; rx_session_event_default(&ev); static rx_camera cam; const ev_choice* c = &g_choice.ev;
    snprintf(ev.location, sizeof ev.location, "%s", c->level); snprintf(ev.event_type, sizeof ev.event_type, "%s", c->activity); snprintf(ev.duration_type, sizeof ev.duration_type, "%s", c->duration_type);
    ev.event_type_id = c->type_id; ev.location_id = c->location_id; ev.track_id = c->track_id; ev.duration = c->duration; ev.vehicle_class = c->vehicle_class; ev.riders = 1; ev.ai_difficulty = 0;
    rx_vita_seed(RP.h.seed); medals_begin(s, &ev); if (g_choice.ncells && rx_session_profile_import(s, g_cells, g_choice.ncells)) say("profile not taken: %s", rx_session_last_error(s)); if (c->equip && rx_session_set_vehicle(s, c->vehicle_owner, c->vehicle_id)) say("vehicle not set");
    rx_vita_spare = 1; if (rx_session_replay_begin_event(s, &g_replay)) say("no replay host: %s", rx_session_last_error(s));
    rx_vita_mode = format() == SERIES_ELIMINATOR ? 5 : format() == SERIES_OVERTAKE ? 6 : format() == SERIES_OUTRUN ? 8 : 0; rx_vita_others = rx_vita_mode ? A.all : 0;
    if (rx_session_event_load(s, &ev)) STOP("event: %s", rx_session_last_error(s)); rx_trim = 21; rx_trim_early = 17 | 32;
    for (int i = 0; i < 4000; i++) { const int st = rx_session_get_state(s); if (st == RX_SESSION_RACING || (st == RX_SESSION_COUNTDOWN && !rx_session_camera(s, &cam))) break; replay_confirm(s); if (rx_session_advance_dt(s, 1 / 60.0f)) STOP("start: %s", rx_session_last_error(s)); }
    int mine = 0, seen = 2; if (!heights_setup(s)) STOP("no ground"); if (heard_too) { sound_race_open(s, c->level, c->activity); static core_calls calls; calls = *snd_core; if (mute) calls.finished = never; snd_core = &calls; } hand_over(s, &mine); if (!dry && !ground_setup()) STOP("no memory for the ground");
    FILE* pcm = NULL; if (sound && !dry && !(pcm = fopen(sound, "wb"))) STOP("%s cannot be written", sound);
    const int total = (int)ceil(T.total * 60 - 0.25); if (only_b > total) only_b = total; if (only_a >= only_b) STOP("nothing of the race is in that time"); uint32_t checks = 0, steps = 0; double played = 0, heard = 0; int late = 0; uint32_t raced = 0; const size_t size = nv12 ? (size_t)w * h * 3 / 2 : (size_t)w * h * 4; fprintf(stderr, "@start %d %d %d %.2f\n", only_b - only_a, w, h, T.total); fflush(stderr);
    if (!dry && !line_open(out, size)) STOP("no memory for the pictures");
    for (int k = 0; k < only_b; k++) {
        const double t = (k + 1) / 60.0; vita_now = 1 + t;
        while (RP.at < RP.size && (played < t - 0.25 / 60 || k == total - 1)) { /* until the race is where this picture is; steps of 1/60 s add up a little unevenly, none is left out or doubled for that */
            static rx_bike_state b; float at[3] = {0}, dt = 0; int skip = 0; static rx_pad pad[4]; if (!rx_session_bike(s, &b)) memcpy(at, b.position[0], 12); checks += (RP.in[RP.at] & RP_CHECK) != 0;
            if (!replay_next(s, &dt, pad, &skip, at)) break; if (RP.wrong) { fprintf(stderr, "@wrong %u %u\n", (unsigned)steps, (unsigned)raced); STOP("the race went another way at step %u. The replay is from another version of the game", (unsigned)steps); }
            if (!raced && rx_session_get_state(s) == RX_SESSION_RACING) raced = 1 + steps;
            if (skip) rx_session_skip_scenario(s); T.time += dt; played += dt; if (g_clock || rx_session_get_state(s) == RX_SESSION_RACING) g_clock += dt * 60; g_left.due = 0;
            rx_session_set_input(s, NULL, pad, 1); replay_confirm(s); if (rx_session_advance_dt(s, dt)) STOP("step %u: %s", (unsigned)steps, rx_session_last_error(s)); steps++; g_sound_dt = dt; hand_over(s, &mine); for (; drawn.k < drawn.n && drawn.at[drawn.k] <= (int)steps; drawn.k++) drawn_more(drawn.more[drawn.k]);
            if (heard_too) for (; heard < played; heard += (double)MIX_BLOCK / MIX_RATE) { static int16_t o[MIX_BLOCK * 2]; snd_pump(); snd_render(o); if (pcm && heard * 60 >= only_a && heard * 60 < only_b) fwrite(o, 4, MIX_BLOCK, pcm); }
        }
        if (__atomic_load_n(&g_wait, __ATOMIC_ACQUIRE) & 4) seen = __atomic_exchange_n(&g_wait, seen, __ATOMIC_ACQ_REL) & 3;
        if (!dry && k >= only_a) { picture(&g_shot[seen], 1 / 60.0f, hud); const uint8_t* p = vita_read(); if (p) { if (!line_put(p)) STOP("the pictures cannot be written"); } else late++; }
        if (k % 60 == 59) fprintf(stderr, "@at %d %u %u\n", k + 1 - only_a, (unsigned)steps, (unsigned)checks), fflush(stderr);
    }
    for (int i = 0; i < late; i++) { const uint8_t* p = vita_read(); if (p && !line_put(p)) STOP("the pictures cannot be written"); }
    if ((!dry && !line_close()) || (pcm && fclose(pcm))) STOP("the disk is full"); fprintf(stderr, "@done %u steps of %u, %u places the same\n", (unsigned)steps, (unsigned)RP.h.steps, (unsigned)checks); fflush(stderr); _exit(0);
}
