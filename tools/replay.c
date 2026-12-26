/* replay rec <file> <slow ms> <sounds> | play <file> <slow ms> <sounds>: is the core the same twice when it is given the same? rec rides a race with uneven steps, bumps and a skipped intro and
 * writes what went in; play gives that to another process's core. Both print a hash of every bone of bike and rider along the way. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "rx_api.h"
#include "rx_replay_api.h"
#include "rx_results.h"
#include "rx_sound.h"
#include "rx_vehicle_audio.h"
#include "events.h"
#include "fmt_db.h"
#include "rx_compass_api.h"
#include "rx_mem.h"
#include "crt.h"
int rx_session_skip_scenario(struct rx_session*); int rx_session_set_vehicle(struct rx_session*, int, int); int rx_session_bump(struct rx_session*, const float*, int);
extern int rx_trim, rx_trim_early;
uint32_t rx_heap_top(void); static uint64_t g_replay;
static void confirm(struct rx_session* s) { for (int i = 0; g_replay && i < 16; i++) { rx_replay_request r; memset(&r, 0, sizeof r); r.size = sizeof r; r.version = RX_REPLAY_API_VERSION; if (rx_session_replay_next(s, g_replay, &r) || rx_session_replay_ack(s, g_replay, &r, RX_REPLAY_APPLIED) || rx_session_replay_ack(s, g_replay, &r, RX_REPLAY_PAINTED)) return; } }
static void self_ride(struct rx_session* s, rx_pad* pad, long tick) {
    static float line[4096 * 3], at[96 * 16], was[2]; static int stuck, resetting; static int16_t steer; static uint8_t gas = 255;
    if (tick % 4 == 0 && rx_session_bike_pose(s, at, 96) > 0) {
        int n = rx_session_race_line(s, line, 4096);
        static rx_compass_state c; static int seen = -9; memset(&c, 0, sizeof c); c.size = sizeof c; c.version = RX_COMPASS_API_VERSION; if (getenv("GATES") && !rx_session_compass(s, &c) && c.valid) { if (seen != c.waypoint_gate) printf("gate %d at %ld\n", seen = c.waypoint_gate, tick), fflush(stdout); for (int i = 0; i < (int)c.count && i < RX_COMPASS_MARKS; i++) if (c.marks[i].type == RX_COMPASS_GATE && c.marks[i].index == c.waypoint_gate + 1) memcpy(line, c.marks[i].pos, 12), n = 1; }
        for (int i = 0; i < n; i++) { const float dx = line[3 * i] - at[12], dz = line[3 * i + 2] - at[14]; if (n > 1 && dx * dx + dz * dz < 1600) continue; const float turn = atan2f(dx * at[0] + dz * at[2], dx * at[8] + dz * at[10]); steer = (int16_t)(fmaxf(-1, fminf(1, turn * 1.5f)) * 32767); gas = fabsf(turn) > 0.6f ? 90 : 255; break; }
        if (tick % 360 == 0) { const float dx = at[12] - was[0], dz = at[14] - was[1]; stuck = rx_session_get_state(s) == RX_SESSION_RACING && dx * dx + dz * dz < 64; if (stuck) resetting = 30; was[0] = at[12]; was[1] = at[14]; }
    }
    pad->lx = steer; pad->right_trigger = gas; if (resetting) resetting--, pad->buttons |= 0x20;
}
typedef struct { float dt; int skip, bump; float dv[3]; rx_pad pad; } step;
int main(int c, char** v) {
    const int rec = !strcmp(v[1], "rec"), slow = atoi(v[3]), sounds = atoi(v[4]); FILE* f = fopen(v[2], rec ? "wb" : "rb"); usleep(slow * 20000);
    setenv("RX_JOB_THREADS", "0", 1); ev_choice e; events_load(fmt_install_open(DATA_DIR "/game")); events_parse(getenv("EVENT") ? getenv("EVENT") : "Supercross/SX_Manchester", &e); struct rx_session* s = rx_session_create(DATA_DIR "/game"); rx_event_spec ev; rx_session_event_default(&ev);
    SU32(0, 0x009cb860, 4711); SU32(0, 0x009cb864, 0); SU32(crt_ptd(), 0x14, 4711);
    snprintf(ev.location, sizeof ev.location, "%s", e.level); snprintf(ev.event_type, sizeof ev.event_type, "%s", e.activity); snprintf(ev.duration_type, sizeof ev.duration_type, "%s", e.duration_type); ev.event_type_id = e.type_id; ev.location_id = e.location_id; ev.track_id = e.track_id; ev.duration = 1; ev.vehicle_class = e.vehicle_class; ev.riders = 1; if (getenv("CLASS")) ev.vehicle_class = atoi(getenv("CLASS"));
    if (getenv("VEH")) { int o = 0, v = 0; sscanf(getenv("VEH"), "%d %d", &o, &v); printf("vehicle %d %d: %d\n", o, v, rx_session_set_vehicle(s, o, v)); }
    rx_session_replay_begin_event(s, &g_replay); if (rx_session_event_load(s, &ev)) return 1; rx_trim = 21; rx_trim_early = 49; uint64_t h = 14695981039346656037u; uint32_t rnd = 99; int held = 0;
    for (long t = 0, end = 0; t < 60 * 100 && (!end || t < end + 60 * 12); t++) {
        const int st = rx_session_get_state(s); step p; memset(&p, 0, sizeof p);
        if (rec) { rnd = rnd * 1103515245 + 12345; const uint32_t r = rnd >> 16; p.dt = r % 5 ? 1 / 60.0f : 1 / 60.0f + (r % 300) / 9000.0f; p.skip = t == 200; if (st == RX_SESSION_RACING) { self_ride(s, &p.pad, t); if (t % 700 == 699) p.bump = 1 + (t % 1400 == 1399), p.dv[0] = 6, p.dv[2] = -3; } fwrite(&p, sizeof p, 1, f); } else if (fread(&p, sizeof p, 1, f) != 1) break;
        if (p.skip) rx_session_skip_scenario(s); if (p.bump) rx_session_bump(s, p.dv, p.bump > 1);
        rx_session_set_input(s, NULL, &p.pad, 1); confirm(s); if (rx_session_advance_dt(s, p.dt)) return printf("step: %s\n", rx_session_last_error(s)), 1; if (slow && t % 50 == 0) usleep(slow * 1000);
        { static rx_vehicle_audio_state a; memset(&a, 0, sizeof a); if (sounds & 1) rx_session_vehicle_audio(s, &a); static rx_sound_state q; memset(&q, 0, sizeof q); if (sounds & 2) rx_session_sound(s, &q); if (sounds & 4 && t % 40 == 0) rx_session_vehicle_audio_finished(s, t / 40 % 8); if (sounds & 8 && st == RX_SESSION_RACING && t % 600 == 0) rx_session_set_driving_camera(s, t / 600 % 4); if (sounds & 16 && st == RX_SESSION_RACING && t % 90 == 0) rx_session_set_driving_camera(s, t / 90 % 4); }
        static float m[2 * 96 * 16]; const int nb = rx_session_bike_pose(s, m, 96), nr = rx_session_rider_pose(s, m + 96 * 16, 96); for (int k = 0; k < 2; k++) for (int j = 0; j < (k ? nr : nb) * 64; j++) h = (h ^ ((uint8_t*)(m + k * 96 * 16))[j]) * 1099511628211u;
        static uint64_t where = 14695981039346656037u; for (int j = 0; j < 12; j++) where = (where ^ ((uint8_t*)(m + 12))[j]) * 1099511628211u; if (getenv("WHERE") && t % 600 == 599) printf("where %016llx\n", (unsigned long long)where); /* the bike's place alone */
        if (getenv("CAMS") && st == RX_SESSION_RACING) { /* the four driving cameras, seen from the bike: right, up, ahead of its place; the view's own right, up, ahead; fov; how far each strays */
            static int since, which = -1; static double sum[4][16], sq[4][16]; static int num[4]; if (which < 0 || ++since > 500) { which = (which + 1) % 4; since = 0; printf("camera %d: %d\n", which, rx_session_set_driving_camera(s, which)); }
            static rx_camera cam; if (since > 120 && !rx_session_camera(s, &cam)) { const int first = which == 3; float X[3], Y[3], Z[3]; const float l = hypotf(m[8], m[10]); if (first) memcpy(X, m, 12), memcpy(Y, m + 4, 12), memcpy(Z, m + 8, 12); else { Z[0] = m[8] / l; Z[1] = 0; Z[2] = m[10] / l; Y[0] = Y[2] = 0; Y[1] = 1; X[0] = Z[2]; X[1] = 0; X[2] = -Z[0]; }
                double v[16]; int n = 0; const float d[3] = {cam.position[0] - m[12], cam.position[1] - m[13], cam.position[2] - m[14]}; const float* of[4] = {d, cam.right, cam.up, cam.forward}; const float* ax[3] = {X, Y, Z}; for (int i = 0; i < 4; i++) for (int j = 0; j < 3; j++) v[n++] = of[i][0] * ax[j][0] + of[i][1] * ax[j][1] + of[i][2] * ax[j][2]; v[n++] = cam.fov; v[n++] = rx_session_first_person_view(s); v[n++] = cam.near_plane; v[n++] = 0;
                if (v[11] > 0.93 && m[5] > 0.9f) /* not in a fall or a turn */ { for (int i = 0; i < 16; i++) sum[which][i] += v[i], sq[which][i] += v[i] * v[i]; num[which]++; } }
            if (t % 3000 == 2999) { rx_vehicle_info vi; memset(&vi, 0, sizeof vi); rx_session_vehicle_info(s, -1, &vi); printf("TYPE %d\n", vi.type); }
            if (t % 3000 == 2999) for (int k = 0; k < 4; k++) { printf("CAM %d n %d:", k, num[k]); for (int i = 0; i < 15 && num[k]; i++) { const double a = sum[k][i] / num[k]; printf(" %.2f~%.2f", a, sqrt(fmax(0, sq[k][i] / num[k] - a * a))); } printf("\n"); }
        }
        if (st == RX_SESSION_FINISHED && !end) end = t, printf("finished at %ld\n", t);
        if (t % 600 == 599) (getenv("GATES") ? printf("heap %u KB\n", (rx_heap_top() - RX_VITA_HEAP_LO) >> 10) : 0), printf("%ld %d %016llx  %.3f %.3f\n", t, st, (unsigned long long)h, m[12], m[14]), fflush(stdout);
    }
    fclose(f); return 0;
}
