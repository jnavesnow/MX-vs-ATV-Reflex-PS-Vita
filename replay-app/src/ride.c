/* ride <packs> <Activity/LEVEL[/track]> <out.rpl> [seconds] [class] [seed] [sound]: a replay without a Vita, for trying the exporter out. A race with uneven steps, bumps and a changed camera is ridden along the race's line in
 * this computer's core and kept as app/replay.inc keeps one, through its own code.
 * sound: 0 as on a Vita whose sound is off; 1 on (the race depends on it, its random numbers at the start line, see find in app.py); 2 and more: on, and the mixer so many ms ahead, as the Vita's own thread may be; below 0: behind */
#define main vita_main
#include "main.c" /* app/, without its lines for the Vita's processor */
#undef main
#include "store.h"
#undef fopen
void as_the_vita(void);
static uint32_t g_step; static int told(struct rx_session* s, int32_t slot) { printf("rev over after step %u\n", (unsigned)g_step); return rx_session_vehicle_audio_finished(s, slot); }
#define STOP(...) return fprintf(stderr, __VA_ARGS__), fputc('\n', stderr), 1
int main(int argc, char** argv) {
    if (argc < 4) STOP("ride <packs> <Activity/LEVEL[/track]> <out.rpl> [seconds] [class] [seed] [sound]"); const int sound = argc > 7 ? atoi(argv[7]) : 1; const double ahead = sound == 1 ? 0 : sound / 1000.0; const double secs = argc > 4 ? atof(argv[4]) : 600; snprintf(vita_data, sizeof vita_data, "%s", argv[1]); vita_talk = getenv("TALK") != NULL; as_the_vita(); setenv("RX_JOB_THREADS", "0", 1);
    char game[1100]; snprintf(game, sizeof game, "%s/game", vita_data); ev_choice e; if (!events_load(fmt_install_open(""))) STOP("no event tables"); events_profile(DIR "profile.txt"); if (!events_parse(argv[2], &e)) STOP("no such event"); if (e.ai_skill < 0) e.ai_skill = 100; if (argc > 5 && atoi(argv[5])) e.vehicle_class = atoi(argv[5]);
    choice_out(&e); RP.choice = g_choice; RP.h.seed = argc > 6 ? atoi(argv[6]) : 4711; RP.h.riders = g_set.riders = 3; RP.on = 1; const ev_choice* c = &g_choice.ev;
    struct rx_session* s = rx_session_create(game); if (!s) STOP("no session: %s", rx_session_last_error(NULL)); rx_event_spec ev; rx_session_event_default(&ev); static rx_camera cam;
    snprintf(ev.location, sizeof ev.location, "%s", c->level); snprintf(ev.event_type, sizeof ev.event_type, "%s", c->activity); snprintf(ev.duration_type, sizeof ev.duration_type, "%s", c->duration_type);
    ev.event_type_id = c->type_id; ev.location_id = c->location_id; ev.track_id = c->track_id; ev.duration = c->duration; ev.vehicle_class = c->vehicle_class; ev.riders = 1; ev.ai_difficulty = 0;
    rx_vita_seed(RP.h.seed); medals_begin(s, &ev); if (g_choice.ncells && rx_session_profile_import(s, g_cells, g_choice.ncells)) fprintf(stderr, "profile not taken: %s\n", rx_session_last_error(s)); if (c->equip && rx_session_set_vehicle(s, c->vehicle_owner, c->vehicle_id)) fprintf(stderr, "vehicle not set\n");
    rx_vita_spare = 1; rx_session_replay_begin_event(s, &g_replay); if (rx_session_event_load(s, &ev)) STOP("event: %s", rx_session_last_error(s)); rx_trim = 21; rx_trim_early = 17 | 32;
    for (int i = 0; i < 4000; i++) { const int st = rx_session_get_state(s); if (st == RX_SESSION_RACING || (st == RX_SESSION_COUNTDOWN && !rx_session_camera(s, &cam))) break; replay_confirm(s); if (rx_session_advance_dt(s, 1 / 60.0f)) STOP("start: %s", rx_session_last_error(s)); }
    if (sound && !sound_open(DIR "sound/", &g_set.sound)) STOP("no sound files"); if (sound) { sound_race_open(s, c->level, c->activity); static core_calls calls; calls = *snd_core; calls.finished = told; snd_core = &calls; }
    uint32_t rnd = RP.h.seed; double t = 0, over = 0, heard = 0; rx_pad pad[4]; memset(pad, 0, sizeof pad); g_script_gas = 1;
    for (int tick = 0; t < secs && RP.on == 1; tick++) {
        rnd = rnd * 1103515245 + 12345; const uint32_t r = rnd >> 16; const float dt = r % 5 ? 1 / 60.0f : 1 / 60.0f + (r % 300) / 9000.0f; float at[3] = {0}; static rx_bike_state b; if (!rx_session_bike(s, &b)) memcpy(at, b.position[0], 12); const int st = rx_session_get_state(s);
        if (st == RX_SESSION_FINISHED) { if (!over) over = t; if (t > over + 4) g_after = 1; } memset(pad, 0, sizeof pad); if (st == RX_SESSION_RACING) self_ride(s, &pad[0], tick);
        if (tick % 1500 == 1499) rx_session_set_driving_camera(s, tick / 1500 % 4), RP.camera = 1 + tick / 1500 % 4; const int bumped = st == RX_SESSION_RACING && tick % 900 == 899; if (bumped) g_bump.dv[0] = 6, g_bump.dv[1] = 0, g_bump.dv[2] = -3, g_bump.crash = tick % 3600 == 3599;
        replay_keep(dt, &pad[0], 0, bumped, 0, at); if (bumped) rx_session_bump(s, g_bump.dv, g_bump.crash); rx_session_set_input(s, NULL, pad, 1); replay_confirm(s); if (rx_session_advance_dt(s, dt)) STOP("step %d: %s", tick, rx_session_last_error(s)); t += dt; g_step = tick;
        if (sound) { static float m[96 * 16]; const int n = rx_session_rider_pose(s, m, 96); if (!rx_session_camera(s, &cam)) {} sound_race(s, dt, &cam, n > 0 ? m + 12 : NULL); for (; heard < t + ahead; heard += (double)MIX_BLOCK / MIX_RATE) { static int16_t o[MIX_BLOCK * 2]; snd_pump(); snd_render(o); } }
    }
    replay_head* h = &RP.h; h->magic = REPLAY_MAGIC; h->build = REPLAY_BUILD; h->stream = RP.size; h->place = 1; h->of = 4; h->year = 2026; h->month = 1; h->day = 1 + h->seed % 28; h->hour = 12; snprintf(h->title, sizeof h->title, "%s", RP.choice.title); snprintf(h->place_name, sizeof h->place_name, "%s", RP.choice.place); snprintf(h->activity, sizeof h->activity, "%s", c->activity); snprintf(h->level, sizeof h->level, "%s", c->level); RP.choice.go = 0;
    FILE* f = fopen(argv[3], "wb"); if (!f) STOP("%s cannot be written", argv[3]); z_stream z; memset(&z, 0, sizeof z); int ok = fwrite(h, sizeof *h, 1, f) == 1 && deflateInit2(&z, 6, Z_DEFLATED, 13, 6, Z_DEFAULT_STRATEGY) == Z_OK && rp_pack(&z, f, &RP.choice, sizeof RP.choice, 0) && rp_pack(&z, f, g_cells, g_choice.ncells * sizeof *g_cells, 0);
    for (uint32_t at = 0; ok && at < RP.size; at += RP_BLOCK) ok = rp_pack(&z, f, RP.block[at / RP_BLOCK], RP.size - at < RP_BLOCK ? RP.size - at : RP_BLOCK, 0); ok = ok && rp_pack(&z, f, NULL, 0, 1); h->raw = z.total_in; h->packed = z.total_out; ok = ok && !fseek(f, 0, SEEK_SET) && fwrite(h, sizeof *h, 1, f) == 1; if (fclose(f) || !ok) STOP("%s was not written whole", argv[3]);
    printf("%s: %u steps, %.1f s, state %d, %u bytes\n", argv[3], (unsigned)h->steps, t, rx_session_get_state(s), (unsigned)(h->packed + sizeof *h)); fflush(stdout); _exit(0);
}
