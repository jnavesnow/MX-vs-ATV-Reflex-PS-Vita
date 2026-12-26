/* own <n>: the n-th of the player's own vehicles with unlock_everything=1, taken from the profile as the Vita does and ridden 5 s in free ride; no n: how many there are */
#include "rx_api.h"
#include "rx_replay_api.h"
#include "rx_vehicle_audio.h"
#include <stdarg.h>
#include "events.c"
#include <time.h>
int rx_session_set_vehicle(struct rx_session*, int, int); static uint64_t R;
void say(const char* f, ...) {}
static void confirm(struct rx_session* s){ for(int i=0;R&&i<16;i++){ rx_replay_request r; memset(&r,0,sizeof r); r.size=sizeof r; r.version=RX_REPLAY_API_VERSION; if(rx_session_replay_next(s,R,&r)||rx_session_replay_ack(s,R,&r,RX_REPLAY_APPLIED)||rx_session_replay_ack(s,R,&r,RX_REPLAY_PAINTED))return; } }
int main(int c, char** v) {
    fmt_install* in = fmt_install_open(DATA_DIR "/game"); events_load(in); events_unlock(!getenv("LOCKED")); const clock_t t = clock(); events_profile("/nonexistent"); const double ms = (clock() - t) * 1e3 / CLOCKS_PER_SEC; static rx_profile_cell cells[16384];
    if (c > 3) g_profile.last = atoi(v[3]);
    if (c > 2) { const int n = events_profile_cells(cells, 16384); FILE* f = fopen(v[2], "wb"); fwrite(cells, sizeof *cells, n, f); fclose(f); return 0; } /* own - <file> [ridden last]: the profile's cells; LOCKED=1: a new player's */
    if (c < 2) { printf("%d vehicles, %d cells, %.1f ms\n", g_profile.nbikes, events_profile_cells(cells, 16384), ms); return 0; }
    const int k = atoi(v[1]), id = g_profile.bike[k].id, model = g_profile.bike[k].model; g_profile.last = id; const int n = events_profile_cells(cells, 16384); setenv("RX_JOB_THREADS", "0", 1);
    struct rx_session* s = rx_session_create(DATA_DIR "/game"); if (!s) return puts("FAIL create"), 1; if (rx_session_profile_import(s, cells, n)) return printf("FAIL profile: %s\n", rx_session_last_error(s)), 1; if (rx_session_set_vehicle(s, 0, id)) return printf("FAIL set %d: %s\n", id, rx_session_last_error(s)), 1;
    rx_event_spec e; rx_session_event_default(&e); e.riders = 1; snprintf(e.location, sizeof e.location, "FR_Alpine"); snprintf(e.event_type, sizeof e.event_type, "FreeRide"); rx_session_replay_begin_event(s, &R); if (rx_session_event_load(s, &e)) return printf("FAIL load %d: %s\n", id, rx_session_last_error(s)), 1;
    int i = 0; for (; i < 4000 && rx_session_get_state(s) != RX_SESSION_RACING; i++) { confirm(s); if (rx_session_advance_dt(s, 1 / 60.f)) return printf("FAIL start %d: %s\n", id, rx_session_last_error(s)), 1; }
    rx_bike_state a, b; rx_session_bike(s, &a); for (int j = 0; j < 300; j++) { rx_pad p[4]; memset(p, 0, sizeof p); p[0].right_trigger = 255; rx_session_set_input(s, NULL, p, 1); confirm(s); if (rx_session_advance_dt(s, 1 / 60.f)) return printf("FAIL step %d: %s\n", id, rx_session_last_error(s)), 1; } rx_session_bike(s, &b);
    rx_vehicle_audio_state q; memset(&q, 0, sizeof q); q.size = sizeof q; q.version = RX_VEHICLE_AUDIO_VERSION; rx_session_vehicle_audio(s, &q); const float dx = b.position[0][0] - a.position[0][0], dz = b.position[0][2] - a.position[0][2];
    printf("%s id %d model %d type %d (core class %d) state %d after %d, moved %.0f ft\n", rx_session_get_state(s) == RX_SESSION_RACING && dx * dx + dz * dz > 400 ? "ok" : "FAIL", id, model, type_of_model(model), q.rider_count ? (int)q.riders[0].vehicle_class : -1, rx_session_get_state(s), i, sqrtf(dx * dx + dz * dz)); fflush(stdout); _exit(0);
}
