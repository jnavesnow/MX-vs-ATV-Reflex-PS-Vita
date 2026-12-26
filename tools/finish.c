/* finish <savings (rx_trim)>: rides a one-lap race along its line on the Mac, then times each second after the finish until the results are up; the number in front is of every bone of bike and rider in every step so far */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "rx_api.h"
#include "rx_replay_api.h"
#include "rx_results.h"
#include "events.h"
#include "rx_podium_api.h"
#include "fmt_db.h"
int rx_session_skip_scenario(struct rx_session*);
extern int rx_trim, rx_trim_early, rx_trim_now; extern uint32_t rx_stage_us[16], (*rx_stage_clock)(void);
static double now(void) { struct timespec t; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
static uint32_t us(void) { return (uint32_t)(now() * 1000); }
static uint64_t g_replay; static int g_fades;
static void confirm(struct rx_session* s) { for (int i = 0; g_replay && i < 16; i++) { rx_replay_request r; memset(&r, 0, sizeof r); r.size = sizeof r; r.version = RX_REPLAY_API_VERSION; if (rx_session_replay_next(s, g_replay, &r) || rx_session_replay_ack(s, g_replay, &r, RX_REPLAY_APPLIED) || rx_session_replay_ack(s, g_replay, &r, RX_REPLAY_PAINTED)) return; g_fades++; } }
static void self_ride(struct rx_session* s, rx_pad* pad, long tick) {
    static float line[4096 * 3], at[96 * 16], was[2]; static int stuck, resetting; static int16_t steer; static uint8_t gas = 255;
    if (tick % 4 == 0 && rx_session_bike_pose(s, at, 96) > 0) {
        const int n = rx_session_race_line(s, line, 4096);
        for (int i = 0; i < n; i++) { const float dx = line[3 * i] - at[12], dz = line[3 * i + 2] - at[14]; if (dx * dx + dz * dz < 1600) continue; const float turn = atan2f(dx * at[0] + dz * at[2], dx * at[8] + dz * at[10]), x = turn * 45000; steer = x > 32000 ? 32000 : x < -32000 ? -32000 : x; gas = fabsf(turn) < 0.4f ? 230 : 110; break; }
        if (tick % 360 == 0) { const float dx = at[12] - was[0], dz = at[14] - was[1]; stuck = rx_session_get_state(s) == RX_SESSION_RACING && dx * dx + dz * dz < 64; if (stuck) resetting = 30; was[0] = at[12]; was[1] = at[14]; }
    }
    pad->lx = steer; pad->right_trigger = gas; if (resetting) resetting--, pad->buttons |= 0x20;
}
int main(int c, char** v) {
    setenv("RX_JOB_THREADS", "0", 1); ev_choice e; events_load(fmt_install_open(DATA_DIR "/game")); events_parse("Supercross/SX_Manchester", &e); struct rx_session* s = rx_session_create(DATA_DIR "/game"); rx_event_spec ev; rx_session_event_default(&ev);
    snprintf(ev.location, sizeof ev.location, "%s", e.level); snprintf(ev.event_type, sizeof ev.event_type, "%s", e.activity); snprintf(ev.duration_type, sizeof ev.duration_type, "%s", e.duration_type); ev.event_type_id = e.type_id; ev.location_id = e.location_id; ev.track_id = e.track_id; ev.duration = 1; ev.vehicle_class = e.vehicle_class; ev.riders = 1;
    rx_session_replay_begin_event(s, &g_replay); if (rx_session_event_load(s, &ev)) return 1; rx_trim = atoi(v[1]); rx_trim_early = rx_trim & 17; rx_stage_clock = us; uint64_t h = 14695981039346656037u;
    double cost = 0, worst = 0; uint32_t sum[16] = {0}; int n = 0, done = 0; for (long t = 0, end = 0; t < 60 * 400 && (!end || t < end + 60 * 60); t++) {
        const int st = rx_session_get_state(s); if (t == 200) rx_session_skip_scenario(s); if (st == RX_SESSION_FINISHED && !end) end = t, printf("finished at %ld\n", t), n = 0, cost = worst = 0;
        rx_pad pad[4]; memset(pad, 0, sizeof pad); if (st == RX_SESSION_RACING) self_ride(s, pad, t); rx_session_set_input(s, NULL, pad, 1); confirm(s); memset(rx_stage_us, 0, sizeof rx_stage_us); const double a = now(); if (rx_session_advance_dt(s, 1 / 60.0f)) return printf("step: %s\n", rx_session_last_error(s)), 1; const double d = now() - a; cost += d; if (d > worst) worst = d; n++; for (int k = 0; k < 9; k++) sum[k] += rx_stage_us[k];
        static rx_results_page p; memset(&p, 0, sizeof p); p.size = sizeof p; p.version = RX_RESULTS_VERSION; if (end && !done && !rx_session_results_page(s, &p) && p.populated) done = 1, printf("results after %.1f s\n", (t - end) / 60.0);
        { static float m[2 * 96 * 16]; const int nb = rx_session_bike_pose(s, m, 96), nr = rx_session_rider_pose(s, m + 96 * 16, 96); for (int k = 0; k < 2; k++) for (int j = 0; j < (k ? nr : nb) * 64; j++) h = (h ^ ((uint8_t*)(m + k * 96 * 16))[j]) * 1099511628211u; }
        if (n == (end ? 300 : 1200)) { static rx_camera cam; rx_session_camera(s, &cam); rx_podium_info i; memset(&i, 0, sizeof i); rx_podium_slot sl[4]; static float b[4 * 96 * 16]; rx_podium_rider w[4]; rx_session_podium(s, &i, w, 4, b, 4 * 96, sl, 4); printf("%016llx ", (unsigned long long)h); printf("%s mean %.2f ms worst %.1f; scenario %d, camera %.0f %.0f, asked %d; stages", end ? "after" : "race", cost / n, worst, i.scenario, cam.position[0], cam.position[2], g_fades); for (int k = 0; k < 9; k++) printf(" %.2f", sum[k] / 1000.0 / n), sum[k] = 0; puts(""); fflush(stdout); n = 0; cost = worst = 0; }
    }
}
