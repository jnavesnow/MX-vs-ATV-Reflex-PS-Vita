/* snd_test <Activity/LEVEL[/track]> <seconds> <out.wav> [full]: rides a race along its line on the Mac and writes what is heard; counts the events. full: the whole core, not the Vita's */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "rx_api.h"
#include "rx_replay_api.h"
#include "events.h"
#include "fmt_db.h"
#include "../sound/sound.h"
#include "../sound/race.h"
extern int rx_trim, rx_trim_early;
static uint64_t g_replay;
static void confirm(struct rx_session* s) { for (int i = 0; g_replay && i < 16; i++) { rx_replay_request r; memset(&r, 0, sizeof r); r.size = sizeof r; r.version = RX_REPLAY_API_VERSION; if (rx_session_replay_next(s, g_replay, &r) || rx_session_replay_ack(s, g_replay, &r, RX_REPLAY_APPLIED) || rx_session_replay_ack(s, g_replay, &r, RX_REPLAY_PAINTED)) return; } }
static void self_ride(struct rx_session* s, rx_pad* pad, long tick) {
    static float line[4096 * 3], at[96 * 16], was[2]; static int stuck, resetting; static int16_t steer; static uint8_t gas = 255;
    if (tick % 4 == 0 && rx_session_bike_pose(s, at, 96) > 0) {
        const int n = rx_session_race_line(s, line, 4096);
        for (int i = 0; i < n; i++) { const float dx = line[3 * i] - at[12], dz = line[3 * i + 2] - at[14]; if (dx * dx + dz * dz < 1600) continue; const float turn = atan2f(dx * at[0] + dz * at[2], dx * at[8] + dz * at[10]), x = turn * 45000; steer = x > 32000 ? 32000 : x < -32000 ? -32000 : (int16_t)x; gas = fabsf(turn) > 0.6f ? 120 : 255; break; }
        if (tick % 360 == 0) { const float dx = at[12] - was[0], dz = at[14] - was[1]; stuck = rx_session_get_state(s) == RX_SESSION_RACING && dx * dx + dz * dz < 64; if (stuck) resetting = 30; was[0] = at[12]; was[1] = at[14]; }
    }
    pad->lx = steer; pad->right_trigger = gas; if (resetting) resetting--, pad->buttons |= 0x20;
}
int rx_session_set_vehicle(struct rx_session*, int, int);
static double now(void) { struct timespec t; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
int main(int c, char** v) {
    setenv("RX_JOB_THREADS", "0", 1); ev_choice e; events_load(fmt_install_open(DATA_DIR "/game")); events_parse(v[1], &e); struct rx_session* s = rx_session_create(DATA_DIR "/game"); rx_event_spec ev; rx_session_event_default(&ev);
    snprintf(ev.location, sizeof ev.location, "%s", e.level); snprintf(ev.event_type, sizeof ev.event_type, "%s", e.activity); snprintf(ev.duration_type, sizeof ev.duration_type, "%s", e.duration_type); ev.event_type_id = e.type_id; ev.location_id = e.location_id; ev.track_id = e.track_id; ev.duration = e.duration; ev.vehicle_class = getenv("CLASS") ? atoi(getenv("CLASS")) : e.vehicle_class; ev.riders = 1; if (getenv("VEHICLE")) printf("vehicle: %d\n", rx_session_set_vehicle(s, 4, atoi(getenv("VEHICLE"))));
    const int full = c > 4; rx_session_replay_begin_event(s, &g_replay); if (rx_session_event_load(s, &ev)) return printf("no event\n"), 1; rx_trim = full ? 0 : 21; rx_trim_early = full ? 0 : 17 | 32;
    const sound_settings set = {1, getenv("NOMUSIC") ? 0 : 60, 75, 100, 1, 100}; if (!sound_open(DATA_DIR "/packs/sound/", &set)) return printf("no sound\n"), 1;
    FILE* f = strcmp(v[3], "-") ? fopen(v[3], "wb") : NULL; static uint8_t head[44]; if (f) fwrite(head, 44, 1, f); uint32_t bytes = 0; double owed = 0, cost = 0, mix = 0, worst = 0, sum = 0, peak = 0; int opened = 0, raced = 0, live = 0; uint64_t h = 14695981039346656037ull; const long end = atof(v[2]) * 60; long heard = 0, t = 0;
    for (; heard < end && t < 60 * 400; t++) {
        const int st = rx_session_get_state(s); rx_pad pad[4]; memset(pad, 0, sizeof pad); if (st == RX_SESSION_RACING) self_ride(s, pad, t), raced++; rx_session_set_input(s, NULL, pad, 1); confirm(s); if (rx_session_advance_dt(s, 1 / 60.0f)) return printf("step: %s\n", rx_session_last_error(s)), 1;
        rx_camera cam; if (rx_session_camera(s, &cam) || st < RX_SESSION_COUNTDOWN) continue; if (!opened++) { sound_race_open(s, e.level, e.activity); printf("memory %u KB\n", ev_bytes() >> 10); } heard++;
        static float bones[69 * 16]; const int nb = rx_session_rider_pose(s, bones, 69); double t0 = now(); sound_race(s, 1 / 60.0f, &cam, nb ? bones + 12 : NULL); cost += now() - t0; if (ev_live > live) live = ev_live; if (getenv("VOICES") && heard == atoi(getenv("VOICES"))) { extern void ev_tell(void); ev_tell(); }
        { static rx_sound_state x; x.size = sizeof x; x.version = RX_SOUND_VERSION; rx_session_sound(s, &x); const uint8_t* p = (const uint8_t*)&x; for (size_t i = 0; i < sizeof x; i++) h = (h ^ p[i]) * 1099511628211ull; }
        if (getenv("TELL")) { static int was = -1; if (engine_state() != was) printf("%.2f engine %d\n", heard / 60.0, was = engine_state()); }
        for (owed += 44100 / 60.0; owed >= MIX_BLOCK; owed -= MIX_BLOCK) { int16_t o[MIX_BLOCK * 2]; snd_pump(); t0 = now(); snd_render(o); const double d = now() - t0; mix += d; if (d > worst) worst = d; snd_blocks++; for (int i = 0; i < 2 * MIX_BLOCK; i++) { sum += (double)o[i] * o[i]; if (abs(o[i]) > peak) peak = abs(o[i]); } if (f) fwrite(o, sizeof o, 1, f); bytes += sizeof o; }
    }
    if (f) { rewind(f); const uint32_t w[11] = {0x46464952, 36 + bytes, 0x45564157, 0x20746d66, 16, 2 << 16 | 1, 44100, 176400, 16 << 16 | 4, 0x61746164, bytes}; fwrite(w, 44, 1, f); fclose(f); }
    printf("%s: %ld s heard, %d s raced, %d events (most at once %d), voices at most %u, level %.0f peak %.0f, cut off %u of %u; a step %.3f ms, a block %.3f ms (worst %.3f); state %016llx\n", v[1], heard / 60, raced / 60, sound_events_played, live, snd_most, sqrt(sum / (bytes / 2 + 1)), peak, snd_over, bytes / 2, cost / heard, mix / snd_blocks, worst, h);
    return 0;
}
