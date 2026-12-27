/* ---- Free Ride in Career: the places where its challenges start, the challenges, the profile they leave ----
 * As the original does it: Start in such a place begins the challenge there (the Free Ride event with EventTypeActivation), its end goes back to the Free Ride. Here
 * each is a fresh start of the program. The core keeps medals, records, what was found and the money itself; its whole profile goes from ride to ride in career.bin */
#include "rx_activation_api.h"
#include "rx_challenge_api.h"
#include <psp2/io/stat.h>
static struct { volatile int before, after, restart, released; int left_post; ui_challenge now; rx_activation_state area; rx_compass_state marks; int hidden_n; int32_t hidden[64]; } g_medals;
static volatile int g_hold; static int free_career(void) { return g_choice.ev.career && !strcmp(g_choice.ev.activity, "FreeRide"); }
static int ride_part(void) { const char* c = g_choice.ev.challenge; return !strcmp(c, "HillClimb") ? 1 : !strcmp(c, "Trailblazer") ? 2 : !strcmp(c, "TargetPractice") ? 3 : 0; } /* as pack_prop.gate has them */
/* before the garage's own import: the profile as the last ride left it */
static void medals_begin(struct rx_session* s, rx_event_spec* ev) {
    if (!free_career()) return;
    FILE* f = fopen(DIR "career.bin", "rb"); if (f) { fseek(f, 0, SEEK_END); const long n = ftell(f); rewind(f); void* b = n > 0 && n < 1 << 20 ? malloc(n) : NULL; if (b && fread(b, 1, n, f) == (size_t)n && rx_session_player_import(s, b, n)) say("medals not taken: %s", rx_session_last_error(s)); free(b); fclose(f); }
    if (rx_session_event_in_career_mode(s, 1)) say("no challenges: %s", rx_session_last_error(s));
    if (!ride_part()) return;
    snprintf(ev->event_activation, sizeof ev->event_activation, "%s", g_choice.ev.challenge); if (!g_secs) rx_session_wait_for_ui(s, 1); /* until its page is read */
}
static void medals_keep(struct rx_session* s) {
    uint32_t n = 0; if (!free_career() || rx_session_player_export(s, NULL, 0, &n) || !n) return; uint8_t* b = malloc(n);
    if (!b || rx_session_player_export(s, b, n, &n)) { say("medals not kept: %s", b ? rx_session_last_error(s) : "no memory"); free(b); return; }
    FILE* f = fopen(DIR "career.new", "wb"); const int ok = f && fwrite(b, 1, n, f) == n; if (f && !fclose(f) && ok) { sceIoRemove(DIR "career.bin"); sceIoRename(DIR "career.new", DIR "career.bin"); if ((f = fopen(DIR "medals_new", "w"))) fclose(f); } else say("medals not kept: career.bin");
    /* the next ride's garage tables carry the money as well */
    const rx_player_snapshot_header* h = (void*)b; const rx_player_snapshot_table* t = (void*)(h + 1); const rx_player_snapshot_column* k = (void*)(t + h->tables); const rx_player_snapshot_cell* c = (void*)(k + h->columns);
    for (uint32_t i = 0; i < h->tables; i++) if (!strcmp(t[i].name, "PlayerRider") && t[i].rows) for (uint32_t j = 0; j < t[i].column_count; j++) if (!strcmp(k[t[i].column_first + j].name, "AccountBalance"))
        for (int q = 0; q < g_choice.ncells; q++) if (!strcmp(g_cells[q].table, "PlayerRider") && !strcmp(g_cells[q].column, "AccountBalance")) g_cells[q].value = (int32_t)c[t[i].cell_first + j].bits;
    free(b);
}
/* after each step */
static void medals_read(struct rx_session* s, const rx_camera* cam, ui_hud* h) {
    static int tick; h->needs = -1; if (strcmp(g_choice.ev.activity, "FreeRide")) return; const int part = ride_part(); tick++;
    const float fx = cam->forward[0], fz = cam->forward[2], fl = sqrtf(fx * fx + fz * fz); rx_compass_state* c = &g_medals.marks; memset(c, 0, sizeof *c); c->size = sizeof *c; c->version = RX_COMPASS_API_VERSION; if (rx_session_compass(s, c)) c->valid = c->count = 0;
    if (part != 1 && fl > 1e-4f) {
        const float deg = acosf(fmaxf(-1, fminf(1, fz / fl))) * 57.29578f; h->compass = 1; h->heading = fx >= 0 ? deg : 360 - deg; h->gate[0] = h->gate[1] = -1;
        for (uint32_t i = 0; c->valid && i < c->count && i < RX_COMPASS_MARKS && h->marks < 20; i++) {
            const rx_compass_mark* m = &c->marks[i]; if (m->type == RX_COMPASS_GATE || (m->type == RX_COMPASS_TARGET && (m->aux || m->index > 15)) || (m->type == RX_COMPASS_AREA && (!c->discovery_mode || m->index > 9))) continue;
            const float dx = m->pos[0] - cam->position[0], dz = m->pos[2] - cam->position[2], d = sqrtf(dx * dx + dz * dz), far = m->type == RX_COMPASS_AREA ? 2500 : 500; float b = d > 0 ? acosf(fmaxf(-1, fminf(1, (fx * dx + fz * dz) / (fl * d)))) * 57.29578f : 0; if (b > 45) b = 45;
            const int k = h->marks++; h->mark[k].icon = m->type == RX_COMPASS_AREA ? m->index : m->type == RX_COMPASS_TARGET ? 10 + m->index : 26; h->mark[k].bearing = dx * cam->right[0] + dz * cam->right[2] < 0 ? -b : b;
            h->mark[k].alpha = m->type == RX_COMPASS_FINISH ? 1 : fmaxf(m->type == RX_COMPASS_TARGET ? 0.1f : 0, 1 - fminf(d * d / (far * far), 1)); if (m->type == RX_COMPASS_FINISH) h->gate_ft = d;
        }
    }
    if (!free_career()) return;
    if (!part) {
        rx_activation_state* a = &g_medals.area; a->size = sizeof *a; a->version = RX_ACTIVATION_API_VERSION; if (rx_session_activation(s, a) || !a->valid) { a->active = 0; a->required_class = -1; }
        h->area = a->active != 0 && a->activity[0] && strcmp(a->activity, "FreeRide"); h->needs = a->required_class; g_script_area = h->area; return;
    }
    if (g_medals.restart) { if (rx_session_challenge_restart(s)) say("challenge: %s", rx_session_last_error(s)); g_medals.restart = g_medals.left_post = 0; }
    if (g_medals.released == 1) { rx_session_wait_for_ui(s, 0); g_medals.released = 2; }
    rx_challenge_state k; memset(&k, 0, sizeof k); k.size = sizeof k; k.version = RX_CHALLENGE_API_VERSION; if (rx_session_challenge(s, &k) || !k.valid) return;
    if (part == 1) { h->climb = 1; h->height = k.value_valid ? k.value : 0; }
    if (part == 3) { h->total = 0; for (uint32_t i = 0; i < c->count; i++) h->total += c->marks[i].type == RX_COMPASS_TARGET; h->finds = h->found = k.value_valid ? (int)(k.value + 0.5f) : 0; }
    if (k.state == 0 && !g_medals.released && !g_medals.before) { ui_challenge* u = &g_medals.now; u->kind = k.kind; memcpy(u->criteria, k.criteria, sizeof u->criteria); u->has_record = k.record_valid; u->record = k.record; __atomic_store_n(&g_medals.before, 1, __ATOMIC_RELEASE); }
    if (k.state == 4 && !g_medals.left_post) {
        g_medals.left_post = 1; rx_challenge_payout p; memset(&p, 0, sizeof p); p.size = sizeof p; p.version = RX_CHALLENGE_PAYOUT_VERSION; const int r = rx_session_challenge_payout(s, g_choice.ev.free_series, &p);
        ui_challenge* u = &g_medals.now; u->kind = k.kind; u->medal = k.medal; u->prize = p.prize; u->bonus = p.bonus; say("challenge %s: %.2f, medal %d, prize %d + %d (%d), %d credits", g_choice.ev.challenge, k.value, k.medal, p.prize, p.bonus, r, p.account_balance); medals_keep(s);
        __atomic_store_n(&g_medals.after, 1, __ATOMIC_RELEASE);
    }
}
/* what stands in the pack for another part of the place, or is put out by the core: markers and flags (in the ordinary Free Ride all of them), the targets that were hit */
static int parts_hidden(struct rx_session* s, moved* out, int n) {
    static int tick, any = -1; if (any < 0) { any = 0; for (uint32_t k = 0; k < H.nprop; k++) any |= g_prop[k].gate >= PART_FREE; } if (!any) return n;
    const int part = pack_part(); int away = 0;
    if (tick++ % 8 == 0) {
        static rx_ambient_entity e[64]; rx_ambient_info info; const int m = rx_session_ambient_entities(s, e, 64, NULL, 0, &info); g_medals.hidden_n = 0;
        for (int i = 0; i < m && i < 64; i++) if (!e[i].kind && !(e[i].flags & 1)) g_medals.hidden[g_medals.hidden_n++] = e[i].entity_id;
    }
    for (uint32_t k = 0; k < H.nprop && n < MOVED - 8; k++) {
        const pack_prop* p = &g_prop[k]; if (p->gate < PART_FREE) continue; int off = p->gate - PART_FREE != part;
        for (int i = 0; !off && i < g_medals.hidden_n; i++) off = g_medals.hidden[i] == p->entity;
        if (!off && part == 3) for (uint32_t i = 0; i < g_medals.marks.count; i++) { const rx_compass_mark* m = &g_medals.marks.marks[i]; if (m->type == RX_COMPASS_TARGET && m->aux && fabsf(m->pos[0] - p->m[12]) < 1 && fabsf(m->pos[2] - p->m[14]) < 1) off = 1; }
        if (off) { out[n].prop = k; out[n].shown = 0; memcpy(out[n++].m, p->m, 64); away++; }
    }
    static int told = -1; if (away != told) told = away, say("%d things of the challenges and games are not shown", away);
    return n;
}
/* the drawing side. 0: go on, 1: that is all for this picture, 2: start again with what g_choice says now */
static int medals_ui(const ui_hud* h, unsigned keys, float dt) {
    static int page; const int part = ride_part(); if (!free_career() || !g_ui) return 0;
    if (!part) { if (!h->area || g_hold || !(keys & UI_START)) return 0; snprintf(g_choice.ev.challenge, sizeof g_choice.ev.challenge, "%s", g_medals.area.activity); g_choice.ev.track_id = g_medals.area.track_id; say("challenge: %s, %d", g_choice.ev.challenge, g_choice.ev.track_id); return ride_part() ? 2 : (g_choice.ev.challenge[0] = 0); }
    if (!page && !g_secs && !g_medals.released && __atomic_load_n(&g_medals.before, __ATOMIC_ACQUIRE)) { page = 1; ui_challenge_open(&g_medals.now, 0); keys = 0; }
    if (!page && !g_secs && __atomic_load_n(&g_medals.after, __ATOMIC_ACQUIRE)) { page = 2; g_script_over = 1; ui_challenge_open(&g_medals.now, 1); keys = 0; }
    if (!page) return 0;
    const int out = ui_challenge_frame(keys, dt); if (!out) return 1;
    if (page == 1) g_medals.released = 1; else g_medals.after = 0; page = 0;
    if (out == PAUSE_RESTART) { g_medals.restart = 1; g_script_over = 0; } if (out == PAUSE_QUIT) { g_choice.ev.challenge[0] = 0; g_choice.ev.track_id = 0; g_choice.ev.round = 1; return 2; } return 1;
}
