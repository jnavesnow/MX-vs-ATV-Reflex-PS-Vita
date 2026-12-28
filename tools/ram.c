/* ram: what a hit by another player does to our bike, on the Mac: our bike at speed, theirs run into it from the side, from behind or landing on it, by solid.py's collision. speed: how much faster they are at us, ft/s */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rx_api.h"
#include "rx_solid.h"
#include "events.h"
#include "fmt_db.h"
int rx_session_skip_scenario(struct rx_session*); extern int rx_trim;
int main(int c, char** v) {
    setenv("RX_JOB_THREADS", "0", 1); rx_trim = 0; const int kind = atoi(v[1]); const float speed = atof(v[2]); ev_choice e; events_load(fmt_install_open(DATA_DIR "/game")); events_parse("National/NAT_Concord", &e); struct rx_session* s = rx_session_create(DATA_DIR "/game"); rx_event_spec ev; rx_session_event_default(&ev);
    snprintf(ev.location, sizeof ev.location, "%s", e.level); snprintf(ev.event_type, sizeof ev.event_type, "%s", e.activity); snprintf(ev.duration_type, sizeof ev.duration_type, "%s", e.duration_type); ev.event_type_id = e.type_id; ev.location_id = e.location_id; ev.track_id = e.track_id; ev.duration = 1; ev.vehicle_class = e.vehicle_class; ev.riders = 1; if (rx_session_event_load(s, &ev)) return 1;
    rx_pad p[4]; memset(p, 0, sizeof p); for (int i = 0; i < 6000 && rx_session_get_state(s) != RX_SESSION_RACING; i++) { if (i == 200) rx_session_skip_scenario(s); rx_session_set_input(s, NULL, p, 1); rx_session_advance_dt(s, 1 / 60.0f); }
    p[0].right_trigger = 160; for (int i = 0; i < 100; i++) { rx_session_set_input(s, NULL, p, 1); rx_session_advance_dt(s, 1 / 60.0f); }
    float me[13]; int32_t solid; rx_session_body(s, me, &solid); rx_solid o[3], out[3]; memset(o, 0, sizeof o); const float *q = me + 3, f[3] = {2 * (q[0] * q[2] + q[1] * q[3]), 0, 1 - 2 * (q[0] * q[0] + q[1] * q[1])}, side[3] = {f[2], 0, -f[0]}; o[0].on = 1; memcpy(o[0].turn, q, 16); memcpy(o[0].vel, me + 7, 12);
    for (int j = 0; j < 3; j++) { const float n = kind == 0 ? side[j] : kind == 1 ? -f[j] : j == 1, gap = kind == 0 ? 4 : kind == 1 ? 8.5f : 6; o[0].at[j] = me[j] + n * gap; o[0].vel[j] -= n * speed; } if (kind == 3) { /* the rear wheel from the side */ for (int j = 0; j < 3; j++) o[0].at[j] = me[j] + side[j] * 4 - f[j] * 5, o[0].vel[j] = me[7 + j] - side[j] * speed; }
    float dv[3] = {0}, us[6] = {0}, lean = 0, v0[3]; memcpy(v0, me + 7, 12); int hits = 0, fell = 0; for (int i = 0; i < 150; i++) {
        rx_session_solids(s, o, out); p[0].right_trigger = 160; rx_session_set_input(s, NULL, p, 1); rx_session_advance_dt(s, 1 / 60.0f); rx_session_solids(s, NULL, out); hits += out[0].hits; for (int j = 0; j < 3; j++) dv[j] += out[0].dv[j], o[0].at[j] += o[0].vel[j] / 60, o[0].vel[j] += out[0].dv[j]; if (out[0].hits) for (int j = 0; j < 6; j++) us[j] += rx_solid_got[j];
        rx_session_body(s, me, &solid); const float up = 1 - 2 * (me[3] * me[3] + me[5] * me[5]); if (i < 60) lean = fmaxf(lean, acosf(up > 1 ? 1 : up) * 57.3f); if (!solid && !fell) fell = i + 1; }
    printf("%s at %2.0f ft/s: %2d steps of contact, we got %.1f ft/s and a spin of %.1f, they got %.1f; leaned up to %.0f degrees; %s\n", (const char*[]){"side", "behind", "on top", "rear wheel"}[kind], speed, hits, sqrtf(us[0] * us[0] + us[1] * us[1] + us[2] * us[2]), sqrtf(us[3] * us[3] + us[4] * us[4] + us[5] * us[5]), sqrtf(dv[0] * dv[0] + dv[1] * dv[1] + dv[2] * dv[2]), lean, fell ? "WE FELL" : "we stayed up"); return 0;
}
