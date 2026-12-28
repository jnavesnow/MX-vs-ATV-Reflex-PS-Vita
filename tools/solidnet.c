/* solidnet <vehicle id> <type>: what the other Vita gets of our body (net/online.c, both ends in one program): its parts have to pass the checks, and from ten messages a second, where it is, how it is turned, how fast and how it spins */
#include <sys/time.h>
static double g_now = 100; static int fake_time(struct timeval* t, void* z) { t->tv_sec = (long)g_now; t->tv_usec = (int)((g_now - (long)g_now) * 1e6); return 0; }
#define gettimeofday fake_time
#include "../net/online.c"
#undef gettimeofday
#include <time.h>
#include "rx_api.h"
int rx_session_set_vehicle(struct rx_session*, int, int); void rx_vita_party_nothing(void);
static void quiet(const char* f, ...) {} static double cpu(void) { struct timespec t; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t); return t.tv_sec * 1e6 + t.tv_nsec / 1e3; }
int main(int c, char** v) {
    setenv("RX_JOB_THREADS", "0", 1); say = quiet; struct rx_session* s = rx_session_create(DATA_DIR "/game"); rx_event_spec ev; rx_session_event_default(&ev); ev.riders = 1; snprintf(ev.location, sizeof ev.location, "FR_Cheyenne"); snprintf(ev.event_type, sizeof ev.event_type, "FreeRide"); ev.vehicle_class = atoi(v[2]); rx_session_set_vehicle(s, 4, atoi(v[1]));
    if (rx_session_event_load(s, &ev)) return printf("load: %s\n", rx_session_last_error(s)), 1; for (int i = 0; i < 4000 && rx_session_get_state(s) != 2; i++) if (rx_session_advance_dt(s, 1 / 60.0f)) return 1;
    static rx_solid_body b; if (rx_session_solid_body(s, &b)) return puts("NOT TOLD"), 1; { static float m[96][16]; float at[13]; rx_session_body(s, at, NULL); rx_session_bike_pose(s, m[0], 96); net_body(&b, at, m[0]); } in_race = 1; lot_from = 90; slot = 0; static peer* p; p = peer_of(7); p->known = 1; p->r.slot = 1; const int size = offsetof(rx_solid_body, part) + b.n * sizeof b.part[0]; got(7, M_BODY, (uint8_t*)&b, size); if (!p->body.n || memcmp(&p->body, &b, size)) return puts("REFUSED"), 1;
    if (rx_session_solid_like(s, 0, &p->body)) return 1; static float bike[96][16], rider[96][16]; mine.nb = 1; mine.nr = 0; p->r.nb = 1; p->r.nr = 0; float was[60][13]; double ea = 0, ev_ = 0, es = 0, et = 0, top = 0; int n = 0; double far = 0, near = 0; int nf = 0, nn = 0;
    const int steps = getenv("STEPS") ? atoi(getenv("STEPS")) : 900; for (int i = 0; i < steps; i++) {
        rx_pad pad[4]; memset(pad, 0, sizeof pad); pad[0].right_trigger = 200; pad[0].lx = getenv("STRAIGHT") ? 0 : (int16_t)(14000 * sinf(i / 40.0f)); rx_session_set_input(s, NULL, pad, 1);
        rx_solid o[3]; memset(o, 0, sizeof o); float me[13]; int32_t solid; rx_session_body(s, me, &solid); o[0].on = !getenv("NONE"); for (int j = 0; j < 3; j++) o[0].at[j] = me[j] + (j == 0 ? ((getenv("NEAR") ? atoi(getenv("NEAR")) : !getenv("STRAIGHT") && (i / 30 & 1)) ? p->body.part[0].size[0] + 3 : 60) : 0), o[0].vel[j] = me[7 + j]; memcpy(o[0].turn, me + 3, 16); rx_session_solids(s, o, NULL);
        const double t = cpu(); if (rx_session_advance_dt(s, 1 / 60.0f)) return 1; const double d = cpu() - t; if (i > 60) { if (i / 30 & 1) near += d, nn++; else far += d, nf++; }
        g_now += 1 / 60.0; rx_session_bike_pose(s, bike[0], 96); rx_session_body(s, was[i % 60], &solid); if (getenv("REL") && i % 100 == 99) { float q[4], *w = was[i % 60]; turn_of(bike[0], q); /* w x y z; the picture is one step further */ const float ax = -w[3], ay = -w[4], az = -w[5], aw = w[6], bw = q[0], bx = q[1], by = q[2], bz = q[3]; printf("REL %d: solid %d, turn from body to picture x %.4f y %.4f z %.4f w %.4f; speed %.0f spin %.2f %.2f %.2f; up %.2f\n", i, solid, aw * bx + ax * bw + ay * bz - az * by, aw * by - ax * bz + ay * bw + az * bx, aw * bz + ax * by - ay * bx + az * bw, aw * bw - ax * bx - ay * by - az * bz, sqrtf(w[7] * w[7] + w[8] * w[8] + w[9] * w[9]), w[10], w[11], w[12], bike[0][5]); } if (!solid) { p->w[0].n = 0; n = n; }
        if (i % 6 == 0 && solid) { state(0, 0, 0, bike, rider); got(7, M_STATE, outbox.d, outbox.n); }
        float at[3], turn[4], vel[3], spin[3]; if (i > 120 && p->w[0].n > 6 && net_at(0, 0, at, turn, vel, spin)) { /* the message is as old as DELAY: compare with what we were then; the body is a step behind the picture */
            const int back = (int)(DELAY * 60 + 0.5f); const float* w = was[(i - back + 1 + 60) % 60]; float dq = 0; double a = 0, q = 0, r = 0; for (int j = 0; j < 3; j++) a += pow(at[j] - w[j], 2), q += pow(vel[j] - w[7 + j], 2), r += pow(spin[j] - w[10 + j], 2); for (int j = 0; j < 4; j++) dq += turn[j] * w[3 + j]; ea += sqrt(a); ev_ += sqrt(q); es += sqrt(r); et += 2 * acosf(fabsf(dq) > 1 ? 1 : fabsf(dq)) * 57.3; double m = 0; for (int j = 0; j < 3; j++) m += w[10 + j] * w[10 + j]; top += sqrt(m); n++; }
    }
    printf("vehicle %s type %s: %d parts, %d bytes, taken; %d moments, off by %.2f ft, %.1f degrees, %.1f ft/s, spin %.2f (of %.2f); a step %.0f us alone, %.0f with one beside\n", v[1], v[2], b.n, size, n, ea / n, et / n, ev_ / n, es / n, top / n, far / nf, near / nn); return 0;
}
