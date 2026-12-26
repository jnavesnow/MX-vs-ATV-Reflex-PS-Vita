/* medals <level> <activity: HillClimb Trailblazer TargetPractice FreeRide> [track]: a Free Ride challenge on the Mac with the Vita's memory rules: criteria, areas, targets, the end */
#include "rx_api.h"
#include "rx_challenge_api.h"
#include "rx_activation_api.h"
#include "rx_compass_api.h"
#include "rx_heap.h"
#include "rx_vita_mem.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
extern int rx_trim, rx_trim_early;
static float top(void) { uint32_t t = RX_VITA_HEAP_LO; for (int i = 0; i < rx_heap_blocks(); i++) { rx_addr a; uint32_t n; int l; rx_heap_block(i, &a, &n, &l); if (a + n > t) t = a + n; } return (t - RX_VITA_HEAP_LO) / 1048576.0f; }
#include "rx_player_snapshot_types.h"
/* the profile as the ride leaves it: what the app keeps of it (app/medals.inc) */
static rx_profile_cell kept[256]; static int nkept;
static void keep(struct rx_session* s, int show) {
    uint32_t need = 0; int r = rx_session_player_export(s, NULL, 0, &need); uint8_t* b = malloc(need + 1); r = rx_session_player_export(s, b, need, &need); const rx_player_snapshot_header* h = (void*)b; if (show) printf(" snapshot %d: %u bytes, %u tables\n", r, need, h->tables); if (h->magic != RX_PLAYER_SNAPSHOT_MAGIC) return;
    const rx_player_snapshot_table* t = (void*)(h + 1); const rx_player_snapshot_column* k = (void*)(t + h->tables); const rx_player_snapshot_cell* x = (void*)(k + h->columns); nkept = 0;
    for (uint32_t i = 0; i < h->tables; i++) if (!strcmp(t[i].name, "PlayerChallenges") || !strcmp(t[i].name, "PlayerCollectables") || !strcmp(t[i].name, "PlayerSeriesStatus") || !strcmp(t[i].name, "PlayerRider"))
        for (uint32_t q = 0; q < t[i].rows; q++) { if (show) printf("  %s %u:", t[i].name, q); for (uint32_t j = 0; j < t[i].column_count; j++) { const rx_player_snapshot_column* w = &k[t[i].column_first + j]; const uint32_t v = x[t[i].cell_first + q * t[i].column_count + j].bits; if (show) printf(" %s(%u)=%d", w->name, w->type, (int)v);
            if (nkept < 256 && strcmp(t[i].name, "PlayerRider")) { rx_profile_cell* o = &kept[nkept++]; memset(o, 0, sizeof *o); strcpy(o->table, t[i].name); strcpy(o->column, w->name); o->row = q; o->type = w->type; o->value = v; } } if (show) printf("\n"); }
    { FILE* f = fopen("build/chal/kept.bin", "wb"); fwrite(b, 1, need, f); fclose(f); } free(b);
}
int main(int c, char** v) {
    setenv("RX_JOB_THREADS", "0", 1); struct rx_session* s = rx_session_create(DATA_DIR "/game"); rx_event_spec e; rx_session_event_default(&e); e.riders = 1; e.ai_difficulty = 0; e.duration = 0; e.duration_type[0] = 0; e.vehicle_class = -1;
    snprintf(e.location, sizeof e.location, "%s", v[1]); strcpy(e.event_type, "FreeRide"); e.event_type_id = 9; e.track_id = c > 3 ? atoi(v[3]) : 0; const int ch = strcmp(v[2], "FreeRide") != 0; if (ch) snprintf(e.event_activation, sizeof e.event_activation, "%s", v[2]);
    e.location_id = !strcmp(v[1], "FR_Alpine") ? 45 : !strcmp(v[1], "FR_Cheyenne") ? 46 : 47;
    { FILE* f = fopen("build/chal/kept.bin", "rb"); if (getenv("KEPT") && f) { static char b[1 << 20]; const uint32_t n = fread(b, 1, sizeof b, f); printf("import %d of %u bytes\n", rx_session_player_import(s, b, n), n); } if (f) fclose(f); }
    printf("%s %s: career %d", v[1], v[2], rx_session_event_in_career_mode(s, !getenv("ARCADE"))); if (ch) printf(" wait %d", rx_session_wait_for_ui(s, 1));
    if (rx_session_event_load(s, &e)) return printf(" FAIL load: %s\n", rx_session_last_error(s)), 1;
    printf(" heap %.1f\n", top()); int n = 0, last = -9; rx_challenge_state k = {sizeof k, 1}; rx_compass_state m = {sizeof m, 1}; rx_activation_state a = {sizeof a, 1};
    for (int i = 0; i < 60 * 330; i++) {
        rx_pad p[4]; memset(p, 0, sizeof p); p[0].right_trigger = 200; p[0].lx = 9000 * sinf(i * 6.2831853f / 240); rx_session_set_input(s, NULL, p, 1);
        if (rx_session_advance_dt(s, 1 / 60.0f)) return printf("FAIL step %d: %s\n", i, rx_session_last_error(s)), 1;
        if (i == 800 && getenv("AMB")) { static rx_ambient_entity z[600]; rx_ambient_info q; const int n = rx_session_ambient_entities(s, z, 600, NULL, 0, &q); printf(" %d ambient\n", n); for (int w = 0; w < n; w++) if (z[w].kind != 4 && !(z[w].flags & 4)) printf("  %d kind %d flags %u %s\n", z[w].entity_id, z[w].kind, z[w].flags, z[w].model); break; }
        if (!ch) { if (i == 900) { rx_session_compass(s, &m); rx_session_activation(s, &a); printf(" free: state %d, discovery %u, %u marks, area valid %u active %u '%s'\n", rx_session_get_state(s), m.discovery_mode, m.count, a.valid, a.active, a.activity); for (uint32_t q = 0; q < m.count; q++) printf("  type %d index %d aux %d at %.0f %.0f %.0f\n", m.marks[q].type, m.marks[q].index, m.marks[q].aux, m.marks[q].pos[0], m.marks[q].pos[1], m.marks[q].pos[2]); keep(s, 1); break; } continue; }
        if (i == 700) rx_session_wait_for_ui(s, 0);
        rx_session_challenge(s, &k); if (k.valid && k.state != last) { last = k.state; rx_session_compass(s, &m); int hit = 0; for (uint32_t q = 0; q < m.count; q++) hit += m.marks[q].type == 2 && m.marks[q].aux; printf(" %.1f s: session %d kind %d state %d medal %d value %d %.2f criteria %.1f %.1f %.1f record %d; %u marks, %d hit\n", i / 60.0f, rx_session_get_state(s), k.kind, k.state, k.medal, k.value_valid, k.value, k.criteria[0], k.criteria[1], k.criteria[2], k.record_valid, m.count, hit); if (k.state == 4) { rx_challenge_payout y = {sizeof y, 1}; const int r = rx_session_challenge_payout(s, 0, &y); printf(" payout %d: paid %u repeat %u medal %d prize %d bonus %d balance %d series %d best %d; counts %d %d %d\n", r, y.paid, y.repeat, y.medal, y.prize, y.bonus, y.account_balance, y.series_id, y.series_best_place, k.record_counts[0], k.record_counts[1], k.record_counts[2]); keep(s, 1); if (n++) break; printf(" restart %d\n", rx_session_challenge_restart(s)); } }
    }
    printf(" end heap %.1f\n", top()); return 0;
}
