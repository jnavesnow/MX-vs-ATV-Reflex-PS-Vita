/* gates <Activity/LEVEL/track> <zone>: where a player of an online race with that gate number stands when the countdown begins (gates.sh runs them all) */
#include "rx_api.h"
#include "rx_replay_api.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "events.h"
extern int rx_vita_zone, rx_vita_gate_was, rx_vita_gate_of; static uint64_t R; void say(const char* f, ...) {}
static void confirm(struct rx_session* s) { for (int i = 0; R && i < 16; i++) { rx_replay_request r; memset(&r, 0, sizeof r); r.size = sizeof r; r.version = RX_REPLAY_API_VERSION; if (rx_session_replay_next(s, R, &r) || rx_session_replay_ack(s, R, &r, RX_REPLAY_APPLIED) || rx_session_replay_ack(s, R, &r, RX_REPLAY_PAINTED)) return; } }
int main(int c, char** v) {
    char a[64], l[64]; int t = 0; if (sscanf(v[1], "%63[^/]/%63[^/]/%d", a, l, &t) < 2) return 1; rx_vita_zone = atoi(v[2]); setenv("RX_JOB_THREADS", "0", 1);
    struct rx_session* s = rx_session_create(DATA_DIR "/game"); rx_event_spec e; rx_session_event_default(&e); snprintf(e.location, sizeof e.location, "%s", l); snprintf(e.event_type, sizeof e.event_type, "%s", a); e.track_id = t; e.riders = 1;
    rx_session_replay_begin_event(s, &R); if (rx_session_event_load(s, &e)) return printf("%s %s: %s\n", v[1], v[2], rx_session_last_error(s)), 1;
    int i = 0; for (; i < 4000 && rx_session_get_state(s) != 2; i++) { confirm(s); if (rx_session_advance_dt(s, 1 / 60.0f)) return printf("%s\n", rx_session_last_error(s)), 1; }
    rx_bike_state b; rx_session_bike(s, &b); printf("%s zone %s: %.1f %.1f %.1f (state %d after %d; the game picked %d of %d)\n", v[1], v[2], b.position[0][0], b.position[0][1], b.position[0][2], rx_session_get_state(s), i, rx_vita_gate_was, rx_vita_gate_of); fflush(stdout); _Exit(0);
}
