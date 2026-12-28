/* solid: our stand-in for another player (solid.py) against the original's own collision of two vehicles, on the Mac. In a race of two real riders the other's body is put
 * near ours in 20000 ways; both ways of colliding must give ours the same push, turn and shove. Then: rams. solid.sh builds it. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "rx_api.h"
#include "rx_game.h"
#include "rx_solid.h"
#include "world.h"
#include "events.h"
#include "fmt_db.h"
int rx_session_solid_body(struct rx_session*, rx_solid_body*); int rx_session_solid_like(struct rx_session*, int, const rx_solid_body*); int rx_session_solids(struct rx_session*, const rx_solid*, rx_solid*); int rx_session_skip_scenario(struct rx_session*); int rx_session_body(struct rx_session*, float*); void rx_solids_collide(rx_addr, float); extern rx_addr rx_solid_ours; void phys_body_update_grid(rx_addr, int32_t); rx_addr phys_body_record(rx_addr);
extern int rx_trim; static float rnd(float a) { return (rand() / (float)RAND_MAX * 2 - 1) * a; }
static double now(void) { struct timespec t; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t); return t.tv_sec * 1e6 + t.tv_nsec / 1e3; }
int main(int c, char** v) {
    setenv("RX_JOB_THREADS", "0", 1); rx_trim = 0; ev_choice e; events_load(fmt_install_open(DATA_DIR "/game")); events_parse(c > 1 ? v[1] : "Supercross/SX_Manchester", &e); struct rx_session* s = rx_session_create(DATA_DIR "/game"); rx_event_spec ev; rx_session_event_default(&ev);
    snprintf(ev.location, sizeof ev.location, "%s", e.level); snprintf(ev.event_type, sizeof ev.event_type, "%s", e.activity); snprintf(ev.duration_type, sizeof ev.duration_type, "%s", e.duration_type); ev.event_type_id = e.type_id; ev.location_id = e.location_id; ev.track_id = e.track_id; ev.duration = 1; ev.vehicle_class = c > 2 ? atoi(v[2]) : e.vehicle_class; ev.riders = 2; ev.ai_difficulty = 1;
    if (rx_session_event_load(s, &ev)) return printf("load: %s\n", rx_session_last_error(s)), 1;
    rx_pad p[4]; memset(p, 0, sizeof p); for (int i = 0; i < 6000 && rx_session_get_state(s) != RX_SESSION_RACING; i++) { if (i == 200) rx_session_skip_scenario(s); rx_session_set_input(s, NULL, p, 1); if (rx_session_advance_dt(s, 1 / 60.0f)) return printf("step: %s\n", rx_session_last_error(s)), 1; }
    p[0].buttons = 0; p[0].right_trigger = 255; for (int i = 0; i < 200; i++) { rx_session_set_input(s, NULL, p, 1); rx_session_advance_dt(s, 1 / 60.0f); }
    rx_solid none[3]; memset(none, 0, sizeof none); rx_session_solids(s, none, NULL); const rx_addr V = rx_solid_ours, W = U32(U32(V, 0x188), 0x20134), A = phys_body_record(U32(V, 0x17c)), base = U32(W, 0x1960); const int n = (int)(U32(W, 0x1964) - base) / 0xe0, a = (A - base) / 0xe0; int b = -1;
    printf("%d bodies, ours %d, mass %.3f inertia %.3f %.3f %.3f\n", n, a, F32(A, 0), F32(A, 0x10), F32(A, 0x14), F32(A, 0x18)); for (int i = 0; i < n; i++) if (i != a && U32(base + 0xe0 * i, 0x2c) && U32(U32(base + 0xe0 * i, 0x2c), 0x10) == U32(U32(A, 0x2c), 0x10)) b = i; if (b < 0) { for (int i = 0; i < n; i++) { const rx_addr O = base + 0xe0 * i; printf("%d: mass %.2f, entity %x, flags %x %x, at %.0f %.0f\n", i, F32(O, 0), U32(O, 0x34), U32(U32(O, 0x2c), 0x10), U32(U32(O, 0x2c), 0x14), F32(O, 0x40), F32(O, 0x48)); } return puts("no second vehicle"), 1; }
    const rx_addr B = base + 0xe0 * b; printf("theirs %d: material %s, shape %s\n", b, U32(A, 0x24) == U32(B, 0x24) ? "the same" : "another", U32(A, 0x2c) == U32(B, 0x2c) ? "the same" : "a copy of its own");
    float m[96 * 16], body[13]; rx_session_bike_pose(s, m, 96); rx_session_body(s, body); printf("bone 0 at %.3f %.3f %.3f, body %.3f %.3f %.3f\n", m[12], m[13], m[14], body[0], body[1], body[2]);
    for (int k = 0; k < 6; k++) { for (int i = 0; i < 40; i++) { p[0].lx = getenv("ONLY") ? k * 8000 - 20000 : 0; if (!getenv("ONLY") && k) break; rx_session_set_input(s, NULL, p, 1); rx_session_advance_dt(s, 1 / 60.0f); } rx_session_bike_pose(s, m, 96); rx_session_body(s, body);
        const float *q = body + 3, R[9] = {1 - 2 * (q[1] * q[1] + q[2] * q[2]), 2 * (q[0] * q[1] + q[2] * q[3]), 2 * (q[0] * q[2] - q[1] * q[3]), 2 * (q[0] * q[1] - q[2] * q[3]), 1 - 2 * (q[0] * q[0] + q[2] * q[2]), 2 * (q[1] * q[2] + q[0] * q[3]), 2 * (q[0] * q[2] + q[1] * q[3]), 2 * (q[1] * q[2] - q[0] * q[3]), 1 - 2 * (q[0] * q[0] + q[1] * q[1])}; float e = 0; for (int j = 0; j < 9; j++) e = fmaxf(e, fabsf(R[j] - m[4 * (j / 3) + j % 3]));
        float d[3], l[3]; for (int j = 0; j < 3; j++) d[j] = body[j] + body[7 + j] / 60 - m[12 + j]; for (int r = 0; r < 3; r++) l[r] = d[0] * m[4 * r] + d[1] * m[4 * r + 1] + d[2] * m[4 * r + 2]; printf("turned alike to %.4f; the body in bone 0: %.4f %.4f %.4f; %.0f ft/s, spin %.2f %.2f %.2f; flags %x\n", e, l[0], l[1], l[2], sqrtf(body[7] * body[7] + body[8] * body[8] + body[9] * body[9]), body[10], body[11], body[12], U32(U32(A, 0x2c), 0x14)); }
    if (getenv("ONLY")) return 0;
    /* the child poses of theirs like ours: only where the wheels stand differs otherwise */
    uint8_t keep_a[0xe0], keep_b[0xe0]; memcpy(keep_a, rx_host(A), 0xe0); memcpy(keep_b, rx_host(B), 0xe0); const uint32_t shape_b = U32(B, 0x2c), events = U32(W, 0x1900); int hits = 0, off = 0, only = 0; double worst = 0, most = 0, t0 = 0; float ref[9], got[9]; srand(5);
    { rx_solid_body b; const rx_addr us = rx_solid_ours; if (getenv("MIX")) rx_solid_ours = U32(B, 0x34); int rx_solid_body_out(rx_solid_body*); const int bad = !rx_solid_body_out(&b); rx_solid_ours = us; if (bad || rx_session_solid_like(s, 0, &b)) return puts("the body cannot be told"), 1; printf("told and made again: %d parts, %.2f heavy, material %d\n", b.n, b.mass, b.material); }
    for (int k = 0; k < 20000; k++) {
        memcpy(rx_host(A), keep_a, 0xe0); memcpy(rx_host(B), keep_b, 0xe0); if (!getenv("MIX")) { SU32(B, 0x2c, U32(A, 0x2c)); for (int j = 0; j < 0x20; j += 4) SU32(B, j, U32(A, j)); } rx_solid o[3]; memset(o, 0, sizeof o); o[0].on = 1;
        float q[4], l = 0; for (int j = 0; j < 4; j++) q[j] = F32(A, 0x50 + 4 * j) + rnd(k & 1 ? 0.3f : 1), l += q[j] * q[j]; for (int j = 0; j < 4; j++) o[0].turn[j] = q[j] / sqrtf(l);
        for (int j = 0; j < 3; j++) o[0].at[j] = F32(A, 0x40 + 4 * j) + rnd(j == 1 ? 3 : 7), o[0].vel[j] = F32(A, 0x60 + 4 * j) + rnd(30), o[0].spin[j] = rnd(4);
        for (int j = 0; j < 3; j++) SF32(B, 0x40 + 4 * j, o[0].at[j]), SF32(B, 0x60 + 4 * j, o[0].vel[j]), SF32(B, 0x70 + 4 * j, o[0].spin[j]); for (int j = 0; j < 4; j++) SF32(B, 0x50 + 4 * j, o[0].turn[j]);
        for (rx_addr O = A;; O = B) { for (int j = 0x80; j < 0xd0; j += 4) SF32(O, j, 0); if (O == B) break; } phys_body_update_grid(W + 0x1954, b); SU32(W, 0x1900, 0);
        uint8_t was[0xe0]; memcpy(was, rx_host(A), 0xe0); rx_world_dynobj_collide_all(W); for (int j = 0; j < 9; j++) ref[j] = F32(A, 0x80 + 16 * (j / 3) + 4 * (j % 3)); const int h = U32(W, 0x1900) != 0, h_n = U32(W, 0x1900);
        memcpy(rx_host(A), was, 0xe0); rx_session_solids(s, o, NULL); SU32(W, 0x1900, 0); const double t = now(); if (getenv("TWICE")) { for (int j = 0x80; j < 0xd0; j += 4) SF32(B, j, 0); rx_set_sp(rx_sp() - 0x140); rx_world_dynobj_collide_all(W); rx_set_sp(rx_sp() + 0x140); } else rx_solids_collide(W, 0); t0 += now() - t; for (int j = 0; j < 9; j++) got[j] = F32(A, 0x80 + 16 * (j / 3) + 4 * (j % 3)); const int g = U32(W, 0x1900) != 0;
        hits += h; only += h != g; double d = 0, z = 0; for (int j = 0; j < 9; j++) d = fmax(d, fabs(ref[j] - got[j])), z = fmax(z, fabs(ref[j])); if (d > 1e-3 * (1 + z) || h != g) { off += h == g; static int told; if (told++ < 12) { printf("  %d: %d %d events; ", k, h_n, (int)U32(W, 0x1900)); for (int j = 0; j < 9; j++) printf(" %.3f/%.3f", ref[j], got[j]); puts(""); } } if (d > worst) worst = d; if (z > most) most = z;
    }
    printf("20000 places: %d touch; one says so and the other not: %d; differ: %d, by at most %.6f (largest value %.2f); %.2f us each\n", hits, only, off, worst, most, t0 / 20000);
    memcpy(rx_host(A), keep_a, 0xe0); memcpy(rx_host(B), keep_b, 0xe0); SU32(B, 0x2c, shape_b); SU32(W, 0x1900, events); phys_body_update_grid(W + 0x1954, b); return off || only || !hits;
}
