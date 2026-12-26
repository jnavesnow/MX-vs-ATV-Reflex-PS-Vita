/* check <level> <activity> [track] [owner vehicle] [steps]: runs an event on the Mac with the Vita's memory rules; prints the game heap it needs. */
#include "rx_api.h"
#include "rx_replay_api.h"
#include "rx_heap.h"
#include "rx_vita_mem.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
int rx_session_set_vehicle(struct rx_session*, int, int); extern int rx_trim, rx_trim_early;
static float top(uint32_t* live) { uint32_t t = RX_VITA_HEAP_LO; *live = 0; for (int i = 0; i < rx_heap_blocks(); i++) { rx_addr a; uint32_t n; int l; rx_heap_block(i, &a, &n, &l); if (a + n > t) t = a + n; if (l) *live += n; } return (t - RX_VITA_HEAP_LO) / 1048576.0f; }
static double ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
static uint64_t g_replay; static uint32_t g_path = 2166136261u; static void mix(const void* p, size_t n) { const uint8_t* b = p; while (n--) g_path = (g_path ^ *b++) * 16777619u; }
static void confirm(struct rx_session* s) { for (int i = 0; g_replay && i < 16; i++) { rx_replay_request r; memset(&r, 0, sizeof r); r.size = sizeof r; r.version = RX_REPLAY_API_VERSION; if (rx_session_replay_next(s, g_replay, &r) || rx_session_replay_ack(s, g_replay, &r, RX_REPLAY_APPLIED) || rx_session_replay_ack(s, g_replay, &r, RX_REPLAY_PAINTED)) return; } }
int main(int c, char** v) {
    setenv("RX_JOB_THREADS", "0", 1); struct rx_session* s = rx_session_create(DATA_DIR "/game"); rx_event_spec e; rx_session_event_default(&e); e.riders = 1;
    snprintf(e.location, sizeof e.location, "%s", v[1]); snprintf(e.event_type, sizeof e.event_type, "%s", v[2]); e.track_id = c > 3 ? atoi(v[3]) : 0; if (c < 4 || strcmp(v[2], "WaypointRace")) {}
    if (rx_session_replay_begin_event(s, &g_replay)) printf("no replay host: %s\n", rx_session_last_error(s));
    if (rx_session_event_load(s, &e)) return printf("%s %s FAIL load: %s\n", v[1], v[2], rx_session_last_error(s)), 1;
    if (c > 5 && atoi(v[4]) >= 0) printf("vehicle: %d\n", rx_session_set_vehicle(s, atoi(v[4]), atoi(v[5])));
    uint32_t live; const float loaded = top(&live); { const char* t = getenv("TRIM"); rx_trim = t ? atoi(t) : 21; rx_trim_early = t ? 0 : 49; /* as app/main.c */ } int n = 0;
    while (rx_session_get_state(s) != RX_SESSION_RACING && n < 4000) { confirm(s); if (rx_session_advance_dt(s, 1 / 60.0f)) return printf("%s %s FAIL start: %s\n", v[1], v[2], rx_session_last_error(s)), 1; n++; }
    const int steps = c > 6 ? atoi(v[6]) : 1500; double t0 = ms(), worst = 0; rx_bike_state b;
    for (int i = 0; i < steps; i++) { rx_pad p[4]; memset(p, 0, sizeof p); p[0].right_trigger = 255; p[0].lx = 12000 * sinf(i * 6.2831853f / 240); rx_session_set_input(s, NULL, p, 1); const double t = ms(); confirm(s); if (rx_session_advance_dt(s, 1 / 60.0f)) return printf("%s %s FAIL step %d: %s\n", v[1], v[2], i, rx_session_last_error(s)), 1; if (ms() - t > worst) worst = ms() - t; rx_session_bike(s, &b); mix(b.position, sizeof b.position); }
    rx_terrain_info ti; rx_session_terrain(s, &ti); rx_session_bike(s, &b); const float end = top(&live); const int N = ti.samples; float *H = malloc(4l * N * N), lo = 1e9f, hi = -1e9f; rx_session_terrain_heights(s, H, 0, 0, N, N); for (long i = 0; i < (long)N * N; i++) { lo = fminf(lo, H[i]); hi = fmaxf(hi, H[i]); } mix(H, 4l * N * N);
    printf("%s %s %d: heap %.1f loaded, %.1f after (live %.1f), start after %d steps, step %.2f worst %.2f ms, ground %d, %.0f..%.0f high, ride %08x, stray %u, at %.0f %.0f %.0f\n", v[1], v[2], e.track_id, loaded, end, live / 1048576.0, n, (ms() - t0) / steps, worst, ti.samples, lo, hi, g_path, rx_vita_stray_bytes(), b.position[0][0], b.position[0][1], b.position[0][2]);
    return 0;
}
