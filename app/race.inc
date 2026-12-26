/* ---- what the race's display shows, read by the game's thread after each step (as the SHIELD viewer reads it), and its pages ---- */
static uint64_t g_replay; static float g_fade[4], g_fade_rate; static volatile int g_hold, g_after; static volatile int g_results_ready;
/* The finish plays the original's replay, which asks whoever draws the game for its viewport and fades and holds the next step until they are confirmed */
static void replay_confirm(struct rx_session* s) {
    g_fade[3] = fminf(fmaxf(g_fade[3] + g_fade_rate, 0), 1); if (!g_replay) return;
    for (int i = 0; i < 16; i++) {
        rx_replay_request r; memset(&r, 0, sizeof r); r.size = sizeof r; r.version = RX_REPLAY_API_VERSION;
        if (rx_session_replay_next(s, g_replay, &r) || rx_session_replay_ack(s, g_replay, &r, RX_REPLAY_APPLIED) || rx_session_replay_ack(s, g_replay, &r, RX_REPLAY_PAINTED)) return;
        if (r.operation != RX_REPLAY_FADE) continue;
        float sec; memcpy(&sec, &r.duration_bits, 4); const float step = sec > 1 / 60.0f ? 1 / (60 * sec) : 1; for (int k = 0; k < 3; k++) memcpy(&g_fade[k], &r.rgba_bits[k], 4);
        if (r.fade_kind == 3) g_fade_rate = step; else { g_fade[3] = 1; g_fade_rate = -step; } /* 3 covers and is asked again every step it lasts; 2 clears */
    }
}
/* waypoint races: the camera's heading and the next two gates, as the original's compass shows them */
static void compass_read(struct rx_session* s, const rx_camera* cam, ui_hud* h) {
    h->gate[0] = h->gate[1] = -1; medals_read(s, cam, h); if (strcmp(g_choice.ev.activity, "WaypointRace")) return;
    rx_compass_state c; memset(&c, 0, sizeof c); c.size = sizeof c; c.version = RX_COMPASS_API_VERSION; if (rx_session_compass(s, &c) || !c.valid) return;
    const float fx = cam->forward[0], fz = cam->forward[2], fl = sqrtf(fx * fx + fz * fz); if (fl < 1e-4f) return;
    const float deg = acosf(fmaxf(-1, fminf(1, fz / fl))) * 57.29578f; h->compass = 1; h->heading = fx >= 0 ? deg : 360 - deg;
    g_ways_gate = c.waypoint_gate;
    for (int i = 0; !c.waypoint_finished && i < (int)c.count && i < RX_COMPASS_MARKS; i++) {
        const int k = c.marks[i].index - (c.waypoint_gate + 1); if (c.marks[i].type != RX_COMPASS_GATE || k < 0 || k > 1) continue;
        const float dx = c.marks[i].pos[0] - cam->position[0], dz = c.marks[i].pos[2] - cam->position[2], d = sqrtf(dx * dx + dz * dz); float b = d > 0 ? acosf(fmaxf(-1, fminf(1, (fx * dx + fz * dz) / (fl * d)))) * 57.29578f : 0; if (b > 45) b = 45;
        h->gate[k] = c.marks[i].index; h->bearing[k] = dx * cam->right[0] + dz * cam->right[2] < 0 ? -b : b; if (!k) h->gate_ft = d;
    }
}
static void results_read(struct rx_session* s) {
    static rx_results_page p; memset(&p, 0, sizeof p); p.size = sizeof p; p.version = RX_RESULTS_VERSION; if (g_results_ready || rx_session_results_page(s, &p) || !p.populated || p.rows <= 0) return;
    ui_results* r = &g_results; r->ready = 1; r->rows = p.rows < UI_RESULT_ROWS ? p.rows : UI_RESULT_ROWS; r->columns = p.columns < 3 ? p.columns : 3; memcpy(r->title, p.title, sizeof r->title);
    for (int i = 0; i < r->rows; i++) { r->row[i].index = p.row[i].index; r->row[i].local = p.row[i].local; memcpy(r->row[i].name, p.row[i].name, sizeof r->row[i].name); for (int c = 0; c < 3; c++) snprintf(r->row[i].cell[c], UI_CELL, "%.15s", p.row[i].cell[c]); }
    if (!strcmp(g_choice.ev.activity, "Freestyle") && r->row[0].cell[2][0]) { static rx_mode_results v; memset(&v, 0, sizeof v); v.size = sizeof v; v.version = RX_MODE_RESULTS_VERSION; if (!rx_session_mode_results(s, &v)) for (uint32_t i = 0; i < v.count; i++) if (v.rows[i].slot == 0) snprintf(r->row[0].cell[2], UI_CELL, "%s", v.rows[i].best_trick); } /* the whole key */
    __atomic_store_n(&g_results_ready, 1, __ATOMIC_RELEASE);
}
/* in a cutscene (intro, finish) the original hides the live rider and bike as each shot needs, and stands its own rider where the script puts it: ours is drawn with those bones */
static void podium_read(struct rx_session* s, shot* o) {
    static int playing, ticks; o->intro = 0; if (!playing && rx_session_get_state(s) == RX_SESSION_RACING && ticks++ % 8) return;
    rx_podium_info i; memset(&i, 0, sizeof i); rx_podium_rider who[4]; static float bones[4 * 96][16]; rx_podium_slot slot[4]; memset(slot, 0, sizeof slot);
    if (rx_session_podium(s, &i, who, 4, bones[0], 4 * 96, slot, 4) || !i.scenario) { playing = 0; return; } playing = 1; o->intro = i.scenario == 3;
    int live = 1; for (int k = 0; k < i.slots && k < 4; k++) if (slot[k].slot == 0) { live = slot[k].rider_drawn; if (!slot[k].vehicle_drawn) o->nb = 0; if (!live) o->nr = 0; }
    /* in the finish replay the live rider rides, while the script's own already counts as visible, unmoved in the middle of the map */
    for (int k = 0; !live && k < i.riders && k < 4; k++) if (who[k].slot == 0 && who[k].visible && who[k].placed && who[k].bones > 0 && who[k].bones <= 96) { memcpy(o->rider, bones[who[k].first_matrix], who[k].bones * 64); o->nr = who[k].bones; }
}
static void race_read(struct rx_session* s, shot* o) {
    ui_hud* h = &o->hud; memset(h, 0, sizeof *h); h->countdown = -1; h->on_track = 1; memcpy(o->fade, g_fade, sizeof o->fade);
    podium_read(s, o); g_in_intro = o->intro;
    rx_race_state r; memset(&r, 0, sizeof r); rx_hud_state u; memset(&u, 0, sizeof u); if (rx_session_race(s, &r) || rx_session_hud(s, &u) || !r.valid) return;
    h->valid = 1; h->state = r.state; h->laps_done = r.laps_completed; h->num_laps = r.num_laps; h->place = r.place; h->riders = r.riders; h->countdown = r.countdown_step; h->lap_time = r.lap_time; h->last_lap = r.last_lap; h->best_lap = r.best_lap; h->race_time = r.race_time;
    if (u.valid) { h->speed = u.speed; h->penalty = u.penalty; h->on_track = u.on_track; h->wrong_way = u.wrong_way; h->hold_clock = u.hold_clock; h->hold_until = u.hold_until; }
    rx_race_hud_state m; memset(&m, 0, sizeof m); m.size = sizeof m; m.version = RX_RACE_HUD_VERSION; if (!rx_session_race_hud(s, &m) && m.valid && (m.activity_type == 5 || m.activity_type == 12 || ride_part())) { h->has_clock = 1; h->clock = m.clock; h->clock_limit = m.clock_limit; h->clock_counts_up = m.clock_counts_up; }
    rx_reflex_hud_state a; memset(&a, 0, sizeof a); a.size = sizeof a; a.version = RX_REFLEX_HUD_VERSION; if (!rx_session_reflex_hud(s, &a) && a.valid && a.shown) h->arrows = a.lit_mask;
    if (m.valid) {
        if (!ride_part()) h->finds = m.discovery_events, h->found = m.discovery_found, h->total = m.discovery_total;
        h->gate_events = m.gate_events; h->gate_number = m.gate_number; h->gate_total = m.gate_total;
        if (m.activity_type == 5) { h->judged = 1; memcpy(h->bars, m.judge_bars, sizeof h->bars); h->final_events = m.final_events; h->final_shown = m.final_shown; memcpy(h->final, m.final_scores, sizeof h->final); h->ending = m.activity_mode != 0 && m.activity_mode != 2 && m.activity_mode != 3 && m.clock >= m.clock_limit - 5; }
        if (m.activity_type == 12) { h->section = m.section_current; h->section_time = m.section_time; h->section_best = m.section_best; h->sections = rx_vita_sections(s, 0, h->mine, 8); }
    }
    rx_race_format_state k; memset(&k, 0, sizeof k); k.size = sizeof k; k.version = RX_RACE_FORMAT_VERSION; if (!rx_session_race_format(s, &k) && k.valid) { h->mode = k.activity_mode; h->outrun = k.activity_mode == 8 && k.section >= 0; h->outrun_time = k.section_time; if (k.activity_mode == 8 && r.state >= 3) g_failed_run = rx_vita_failed(s); }
    rx_stunt_hud_state t; memset(&t, 0, sizeof t); t.size = sizeof t; t.version = 1; if (!rx_session_stunt_hud(s, &t) && t.valid) { h->stunt_events = t.events; h->stunt_restarts = t.restart_events; h->stunts = t.count < 3 ? t.count : 3; for (int i = 0; i < h->stunts; i++) snprintf(h->stunt[i][0], 48, "%s", t.entries[i].trick), snprintf(h->stunt[i][1], 48, "%s", t.entries[i].stunt); }
    compass_read(s, &o->cam, h); if (r.state >= 3 && !ride_part() && !party()) results_read(s);
}
/* the drawing side: the display, the name card, the pause menu, the results. 1: that race again, 2: back to the menus */
static int race_ui(shot* o) {
    N.prog = o->hud.laps_done << 16 | A.me; if (party()) party_hud(o, &o->hud); else riders_hud(&o->hud, o->clock); if (party() && !g_results_ready && party_results(&g_results)) g_results_ready = 1;
    if (g_online && A.mine && !party()) { static int told; if (!told++) net_finish(A.mine, o->hud.best_lap); }
    static double last; const double now = now_ms(); const float dt = fminf(last ? (now - last) / 1000 : 0, 0.1f); last = now; const unsigned keys = menu_keys();
    if (o->fade[3] > 0.004f) { pack_vert* v = gfx_room(1); if (v) { uint32_t c = 0; for (int k = 0; k < 4; k++) c |= (uint32_t)(fminf(fmaxf(o->fade[k], 0), 1) * 255) << 8 * k; for (int i = 0; i < 4; i++) { const pack_vert q = {{(i == 1 || i == 2) * 1280, (i > 1) * 720, 0}, {0, 0}, c}; v[i] = q; } gfx_flat(); sceGxmSetFragmentProgram(g_ctx, g_fshade); draw(1, FLAT, v, g_quad_i, 6); } }
    if (!g_ui) { return keys & UI_START ? 2 : 0; }
    if (RP.on == 2) return replay_ui(o, keys, dt);
    const int show = !g_set.hud && !g_after && (!o->hud.valid || (o->hud.state >= 1 && o->hud.state < 4));
    static int ruled; if (!ruled && !g_online && !g_secs) { const char* k = free_career() && (ride_part() || g_choice.ev.round) ? NULL : rules_type(); /* not again on the way back from a challenge */ ruled = k && ui_rules_open(k, &g_set.rules_seen) ? 1 : 2; if (ruled == 1) g_hold = 1; }
    if (ruled == 1) { g_hold = 1; if (ui_rules_frame(keys, dt)) ruled = 2, g_hold = 0; return 0; }
    { const int c = g_hold ? 0 : medals_ui(&o->hud, keys, dt); if (c) return c - 1; }
    if (g_hold) {
        if (show) ui_hud_draw(&o->hud, 0); const int c = ui_pause_frame(keys, dt); if (c == PAUSE_RESUME) g_hold = 0; if (c == PAUSE_QUIT && (g_choice.ev.series || free_career())) career_leave(0); if (ride_part() && c == PAUSE_RESTART) { g_medals.restart = 1; g_hold = 0; return 0; } if (ride_part() && c == PAUSE_QUIT) { g_choice.ev.challenge[0] = 0; g_choice.ev.track_id = 0; g_choice.ev.round = 1; return 1; } return c == PAUSE_RESTART && !g_online ? 1 : c >= PAUSE_RESTART ? 2 : 0;
    }
    if (g_after) { if (g_online) { static int came; int n = 0; for (int i = 0; i < A.n; i++) n += ai_home(i, o->hud.num_laps) != ~0u; if (n != came) { came = n; static ui_results r; r = g_results; riders_results(&r, o->hud.num_laps); if (!party()) ui_results_update(&r); } } const int c = ui_results_frame(keys, dt); if (c == PAUSE_SAVE) { ui_replay_offer(replay_save() ? 2 : 3); return 0; } if (c == PAUSE_QUIT && g_choice.ev.series) { if (g_series.next == 1) return 1; career_leave(!g_series.next); } return c == PAUSE_RESTART ? 1 : c == PAUSE_QUIT ? 2 : 0; }
    if (keys & UI_START) { g_hold = 1; ui_pause_open(); }
    if (show) ui_hud_draw(&o->hud, dt); if (o->intro) ui_intro_draw(dt); else ui_intro_hide();
    if (__atomic_load_n(&g_results_ready, __ATOMIC_ACQUIRE)) { g_after = g_script_over = 1; static ui_results r; r = g_results; if (!party()) riders_results(&r, o->hud.num_laps); replay_result(&r); ui_replay_offer(RP.on == 1 || RP.on == 3); career_over(o->hud.num_laps, g_results.row[0].name[0] ? g_results.row[0].name : "Player"); ui_results_open(&r); }
    return 0;
}
