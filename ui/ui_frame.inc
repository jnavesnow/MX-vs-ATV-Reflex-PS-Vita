static int menu_input(unsigned pressed) {
    const int d = pressed & UI_RIGHT ? 1 : pressed & UI_LEFT ? -1 : 0;
    if (d && g_list) {
        const int old = g_list->list_index;
        int i = old + d;
        while (i >= 0 && i < g_list->nkids && !g_list->kids[i]->focusable) i += d;
        if (i >= 0 && i < g_list->nkids && i < 4) { g_list->list_index = i; focus_item(i, old); sfx_ui("LeftRightDirectional"); }
        else sfx_ui("DirectionalFail");
    }
    int n;
    events_types(&n);
    if (pressed & UI_ACCEPT && g_list && g_list->list_index == 0 && n) { sfx_ui("Accept"); leave(P_EVENTS); }
    else if (pressed & UI_ACCEPT && g_list && g_list->list_index == 2) { sfx_ui("Accept"); leave(P_MULTI); }
    else if (pressed & UI_ACCEPT && g_list && g_list->list_index == 1) { sfx_ui("Accept"); leave(P_CAREER); }
    else if (pressed & UI_ACCEPT && g_list && g_list->list_index == 3) { sfx_ui("Accept"); leave(P_REPLAYS); }
    else if (pressed & UI_MISC) { sfx_ui("Accept"); g_garage_from = P_MENU; leave(P_GARAGE); }
    else if (pressed & UI_TOGGLE) { sfx_ui("Accept"); leave(P_OPTIONS); }
    else if (pressed & UI_BACK) { sfx_ui("Back"); leave(P_TITLE); }
    return pressed & UI_START ? UI_QUIT : UI_STAY;
}
static void events_input(unsigned pressed) {
    if (posters_move(&g_event_row, pressed)) { sfx_ui("LeftRightDirectional"); events_format(); }
    else if (pressed & (UI_LEFT | UI_RIGHT)) sfx_ui("DirectionalFail");
    if (pressed & UI_ACCEPT) { sfx_ui("Accept"); leave(P_VEHICLE); }
    else if (pressed & UI_BACK) { sfx_ui("Back"); leave(P_MENU); }
}
static int locations_input(unsigned pressed) {
    if (pressed & UI_TOGGLE && has_rules()) { sfx_ui("Accept"); rules_focus(!g_rules); }
    if (pressed & UI_MISC) {
        sfx_ui("Accept");
        node* map = named(g_locations->root, "Track Preview");
        const int to_map = map && !map->visible;
        set_shown(g_locations->root, "Track Preview", to_map);
        set_shown(g_locations->root, "Location Preview", !to_map);
    }
    if (g_rules) {
        const int up = pressed & UI_DOWN ? 1 : pressed & UI_UP ? -1 : 0, side = pressed & UI_RIGHT ? 1 : pressed & UI_LEFT ? -1 : 0;
        if (up && g_rule_row + up >= 0 && g_rule_row + up < 3) {
            sfx_ui("UpDownDirectional");
            node* list = named(g_locations->root, "RulesList");
            g_rule_row += up;
            if (list) list->list_index = g_rule_row;
        }
        if (side) {
            const int was = g_duration + 100 * g_class + 10000 * ai_index();
            if (g_rule_row == 1) g_ai = ai_step(side);
            if (g_rule_row == 0 && g_duration + side >= 0 && g_duration + side < g_durations.n) g_duration += side;
            if (g_rule_row == 2 && g_class + side >= 0 && g_class + side < g_nclasses) g_class += side;
            sfx_ui(was != g_duration + 100 * g_class + 10000 * ai_index() ? "LeftRightDirectional" : "DirectionalFail");
            rules_format();
        }
    } else if (posters_move(&g_location_row, pressed)) { sfx_ui("LeftRightDirectional"); locations_format(); if (has_rules()) rules_format(); }
    else if (pressed & (UI_LEFT | UI_RIGHT)) sfx_ui("DirectionalFail");
    if (pressed & UI_BACK) { sfx_ui("Back"); leave(P_VEHICLE); }
    else if (pressed & UI_ACCEPT && g_nplaces) {
        sfx_ui("Accept");
        events_default_choice(chosen_type(), &g_places[g_location_row.index], &g_choice);
        if (has_rules()) {
            if (g_durations.n) g_choice.duration = g_durations.value[g_duration];
            if (g_nclasses) g_choice.vehicle_class = g_class_id[g_class];
            g_choice.ai_skill = AI_SKILLS[ai_index()].skill;
        }
        choice_vehicle();
        return UI_RACE;
    }
    return UI_STAY;
}

int ui_frame(unsigned pressed, float dt) {
    int out = UI_STAY;
    g_clock += dt;
    if (g_next >= 0) {
        pressed = 0;
        if ((g_wait -= dt) <= 0) { const int p = g_next; g_next = -1; enter(p); }
    }
    if (g_page == P_TITLE) {
        if (pressed & (UI_START | UI_ACCEPT)) { sfx_ui("Accept"); enter(P_MENU); }
    } else if (g_next < 0) {
        if (g_page == P_MENU) out = menu_input(pressed);
        else if (g_page == P_EVENTS) events_input(pressed);
        else if (g_page == P_VEHICLE) { if (!guest_lost()) vehicle_input(pressed); }
        else if (g_page == P_OPTIONS) options_page_input(pressed);
        else if (g_page == P_GARAGE) garage_input(pressed);
        else if (g_page == P_RIDER) wardrobe_input(pressed);
        else if (g_page == P_RIDES) rides_input(pressed);
        else if (g_page == P_PARTS) wardrobe_input(pressed);
        else if (g_page == P_CAREER) career_input(pressed);
        else if (g_page == P_SERIES) out = series_input(pressed);
        else if (g_page == P_REWARDS) rewards_input(pressed);
        else if (g_page == P_MULTI) multi_input(pressed);
        else if (g_page == P_CREATE) create_input(pressed);
        else if (g_page == P_SESSIONS) sessions_input(pressed);
        else if (g_page == P_LOBBY) out = lobby_input(pressed);
        else if (g_page == P_REPLAYS) out = replays_input(pressed);
        else if (g_page == P_MOTOCARD) motocard_input(pressed);
        else if (g_page == P_TRICKS) tricks_input(pressed);
        else out = locations_input(pressed);
    }
    if (g_page == P_EVENTS) posters_tick(&g_event_row, dt);
    if (g_page == P_LOCATIONS) posters_tick(&g_location_row, dt);
    if (g_page == P_CAREER) posters_tick(&g_group_row, dt);
    if (g_page == P_SERIES) posters_tick(&g_series_row, dt);
    if (g_page == P_SERIES && g_asking) tick(g_popup, dt);
    if (g_unfit_open) tick(g_unfit, dt);
    if (g_page == P_VEHICLE) vehicle_tick(dt);
    if (g_page == P_GARAGE || g_page == P_RIDER || g_page == P_RIDES || g_page == P_PARTS) garage_tick(dt);
    tick(g_background, dt);
    tick(page_layer(g_page), dt);
    if (g_page != P_TITLE) { tick(g_legend, dt); tick(g_header, dt); }
    begin();
    draw_layer(g_background);
    draw_layer(page_layer(g_page));
    if (g_page != P_TITLE) { draw_layer(g_legend); draw_layer(g_header); }
    if (g_page == P_RIDES && g_ride_stage == 3) draw_layer(g_tuning);
    if (g_poor_open) draw_layer(g_poor);
    if (g_unfit_open) draw_layer(g_unfit);
    if (((g_page == P_RIDER || g_page == P_PARTS) && g_shop_stage == 3) || (g_page == P_RIDES && g_ride_stage == 2) || (g_page == P_SERIES && g_asking)) draw_layer(g_popup);
    flush();
    return out;
}

void ui_loading(void) {
    static layer* of; static double last; const double now = sceKernelGetProcessTimeWide() / 1000000.0; /* its circle turns, in quarters of a second as the pictures come: to be seen alive */ static node* ring;
    if (of != g_loading) { of = g_loading; ring = named(g_loading->root, "LoadingImage1"); play(g_loading, "LayerIn", g_loading->root); for (int i = 0; i < 30; i++) tick(g_loading, 0.1f); }
    else for (float dt = fminf(now - last, 1); dt > 0; dt -= 0.1f) tick(g_loading, dt);
    if (ring) ring->rot = fmodf(now * 180, 360); last = now;
    begin();
    draw_layer(g_background);
    draw_layer(g_loading);
    flush();
}

const ev_choice* ui_choice(void) { return &g_choice; }

/* a test file names the event instead of the menus: "National/NAT_Concord" */
int ui_event_from_file(const char* game_dir, const char* path_name, ev_choice* out) {
    FILE* f = fopen(path_name, "r");
    if (!f) return 0;
    char line_text[128] = "";
    const int got = fgets(line_text, sizeof line_text, f) != NULL;
    fclose(f);
    if (!got) return 0;
    if (!g_in) g_in = fmt_install_open("");
    return g_in && events_load(g_in) && events_parse(line_text, out);
}

int ui_choice_out(const ev_choice* e, choice_file* c) {
    c->magic = CHOICE_MAGIC; c->go = 1; c->ev = *e; c->title[0] = c->place[0] = c->duration[0] = 0; memset(c->poster, 0, sizeof c->poster); static ev_location all[96]; const int n = events_locations(e->type_id, all, 96);
    for (int i = 0; i < n; i++) if (all[i].location_id == e->location_id && all[i].track_id == e->track_id) { const char* k = events_title_key(all[i].store_product); if (k) snprintf(c->title, sizeof c->title, "%s", k);
        const char* w[3]; if (events_icon(all[i].poster, &w[0], &w[1], &w[2])) for (int j = 0; j < 3; j++) snprintf(c->poster[j], sizeof c->poster[j], "%s", w[j]); }
    ev_durations d; events_durations(e->type_id, &d); if (d.n && e->duration > 0) snprintf(c->duration, sizeof c->duration, "%s", e->duration > 1 ? d.plural : d.singular);
    const char* k = events_location_key(e->location_id); if (k) snprintf(c->place, sizeof c->place, "%s", k);
    /* the ridden vehicle and what is worn */
    const int own = !e->equip || e->vehicle_owner == 0, vehicle = e->equip ? e->vehicle_id : events_last_vehicle(); int parts[64], gear[64];
    const int np = events_vehicle_parts(own ? -1 : 0, vehicle, parts, 64), ng = events_rider_gear(own ? -1 : 0, own ? 0 : e->gear_set, gear, 64);
    c->model = events_model_of(own, vehicle); c->nparts = np < 32 ? np : 32; memcpy(c->part, parts, c->nparts * sizeof *parts); models_choice(c->model, parts, np, gear, ng, &c->look); return np > 0;
}
