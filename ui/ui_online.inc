/* ---- Multiplayer: the original's pages (MultiPlayerSelectMenu.lyr, NetworkSessionSearch.lyr), over net/online.c. A session is named after its host, as NetworkSessionSearch.lua has it.
 * Once in one, the same page lists who is there; the original waited on a practice track there. ---- */
#include "../net/online.h"
static void say_in(node* n, const char* s);
static layer *g_multi, *g_sessions; static node* g_multi_list; static int g_session_i, g_session_top, g_net_missing; /* mode: 0 not online, 1 our own session, 2 a guest */
static net_view g_net; static int g_net_was, g_net_bad; static const char* g_net_note;
static const char* const MULTI[3] = {"Online", "Splitscreen", "Network"};
static void multi_focus(int i, int old) { char s[32]; if (old >= 0) { snprintf(s, sizeof s, "%s_Focused", MULTI[old]); stop(g_multi, s, g_multi->root); snprintf(s, sizeof s, "%s_Unfocused", MULTI[old]); play(g_multi, s, g_multi->root); } snprintf(s, sizeof s, "%s_Unfocused", MULTI[i]); stop(g_multi, s, g_multi->root); snprintf(s, sizeof s, "%s_Focused", MULTI[i]); play(g_multi, s, g_multi->root); }
static void multi_enter(void) { legend("STR_BACK", NULL, NULL, NULL); header("STR_MULTIPLAYER"); play(g_multi, "LayerIn", g_multi->root); if (g_multi_list) multi_focus(g_multi_list->list_index, -1); }
static void multi_input(unsigned pressed) {
    const int d = pressed & UI_RIGHT ? 1 : pressed & UI_LEFT ? -1 : 0;
    if (d && g_multi_list) { const int old = g_multi_list->list_index, i = old + d; if (i >= 0 && i < 3) { g_multi_list->list_index = i; multi_focus(i, old); sfx_ui("LeftRightDirectional"); } else sfx_ui("DirectionalFail"); }
    if (pressed & UI_ACCEPT && g_multi_list) {
        if (g_multi_list->list_index) sfx_ui("DirectionalFail"); /* split screen and local network are not built */
        else { sfx_ui("Accept"); g_net_missing = !net_start(DIR, APP_ID_TOO, NULL, say); g_session_i = 0; leave(P_SESSIONS); }
    } else if (pressed & UI_BACK) { sfx_ui("Back"); leave(P_MENU); }
}
static void put(node* in, const char* name, const char* key, const char* text) { node* n = in ? named(in, name) : NULL; if (!n) return; if (key) set_text(n, key); else say_in(n, text); }
static int in_session(void) { return g_net.state == PH_ROOM; }
static int all_ready(void) { if (g_net.ev.type == 22 && g_net.n < 3) return 0; /* Infection: of two riders one begins infected, and the round is over */ for (int i = 0; i < g_net.n; i++) if (!g_net.who[i].ready) return 0; return g_net.n > 1; }
static void sessions_format(void) {
    node *r = g_sessions->root, *both = named(r, "Vertical List"), *list = named(r, "SessionList"), *create = named(r, "Create Session Container"); if (!both || !list || !create) return; char s[160];
    const int lobby = g_page == P_LOBBY, count = lobby ? g_net.n : g_net.state == PH_LOBBY ? g_net.nrooms : 0, rows = list->nkids; if (g_session_i > count || lobby) g_session_i = count;
    if (g_session_i < g_session_top) g_session_top = g_session_i; if (g_session_i < count && g_session_i >= g_session_top + rows) g_session_top = g_session_i - rows + 1; if (g_session_top > count - rows) g_session_top = count - rows; if (g_session_top < 0) g_session_top = 0;
    both->list_index = g_session_i == count; list->list_index = g_session_i - g_session_top;
    for (int i = 0; i < rows; i++) {
        node* k = list->kids[i]; const int d = g_session_top + i; k->visible = d < count || (lobby && d == count && in_session()); if (!k->visible) continue;
        if (d == count) { snprintf(s, sizeof s, "Code %s", g_net.meet); put(k, "Name", NULL, s); put(k, "PlayerCount", NULL, ""); put(k, "Status", NULL, ""); continue; } /* under the players: see net_view */
        if (lobby) { put(k, "Name", NULL, g_net.who[d].name); put(k, "PlayerCount", NULL, ""); if (g_net.who[d].ready) put(k, "Status", "STR_READY_UP", NULL); else put(k, "Status", "STR_VEHICLE_SELECT", NULL); }
        else { put(k, "Name", NULL, g_net.rooms[d].name); snprintf(s, sizeof s, "%d/%d", g_net.rooms[d].players, g_net.rooms[d].max); put(k, "PlayerCount", NULL, s); put(k, "Status", g_net.rooms[d].open ? "STR_LOBBY" : "STR_IN_PROGRESS", NULL); }
    }
    const int host = in_session() && g_net.host == g_net.me; put(create, "Text", !lobby ? "STR_CREATE_SESSION" : g_net.n < (g_net.ev.type == 22 ? 3 : 2) ? "STR_WAITING_FOR_PLAYERS" : host ? all_ready() ? "STR_START_EVENT_TITLE" : "STR_WAITING_FOR_PLAYERS" : "STR_WAITING_FOR_HOST", NULL);
    node* wait = named(r, "SearchingContainer"); const char* note = g_net_note; const char* plain = NULL; if (g_net_missing) plain = "No Photon App ID: put appid.txt in ux0:data/reflex"; else if (g_net_bad) plain = "This Vita does not have that event"; else if (g_net.error[0]) plain = g_net.error;
    else if (!note && !lobby) note = g_net.state == PH_ENTERING || in_session() ? "STR_ONLINE_JOINING_SESSION" : g_net.state != PH_LOBBY ? "STR_SEARCHING" : NULL;
    if (lobby && !in_session() && !plain) note = "STR_ONLINE_CREATING_SESSION";
    static char none[64]; if (!lobby && !count && !note && !plain) { snprintf(none, sizeof none, "No sessions found (%s)", g_net.meet); plain = none; } /* the code has to be the same on every Vita that wants to meet */
    set_shown(r, "NoSessionsFoundContainer", !lobby && !count && !note && !plain); if (wait) wait->visible = note || plain; set_shown(wait, "LoadingSpinner", !plain); if (note || plain) put(wait, "Text", plain ? NULL : note, plain);
    node* info = named(r, "ListInformationContainer"); if (info) info->visible = lobby;
    node* shown = named(r, "SessionInformation"); if (shown) shown->visible = lobby && g_net.has_event;
    if (lobby) { const char* title = NULL; for (int i = 0; i < g_nplaces; i++) if (g_places[i].location_id == g_choice.location_id && g_places[i].track_id == g_choice.track_id) { title = events_title_key(g_places[i].store_product); if (shown) set_picture(shown, "PreviewImage", g_places[i].poster); } put(info, "TotalPlayerCount", title ? title : "STR_EMPTY", NULL); }
}
static void sessions_enter(void) {
    legend("STR_BACK", NULL, NULL, NULL); header(g_page == P_LOBBY ? "STR_SESSION_DETAILS" : "STR_ONLINE"); if (g_page == P_SESSIONS) g_net_mode = 0; g_session_top = 0; net_look(&g_net); sessions_format();
}
/* the host's event in this card's own tables; 0: this Vita does not have it */
static int guest_event(void) {
    int n; const ev_type* t = events_types_online(&n); const net_event* e = &g_net.ev;
    for (int i = 0; i < n; i++) if (t[i].type_id == e->type) {
        g_nplaces = events_locations(e->type, g_places, 64);
        for (int k = 0; k < g_nplaces; k++) if (g_places[k].location_id == e->location && g_places[k].track_id == e->track) {
            if (!gfx_track_here(g_places[k].level)) return 0; ev_durations d; events_durations(e->type, &d); if (!strcmp(t[i].activity, "FreeRide")) d.n = 0; int ok = !d.n; for (int j = 0; j < d.n; j++) ok |= d.value[j] == e->duration; if (!ok) return 0;
            g_event_row.index = i; g_location_row.index = k; events_default_choice(&t[i], &g_places[k], &g_choice); if (d.n) g_choice.duration = e->duration; g_choice.vehicle_class = e->vehicle_class; g_choice.ai_skill = 0; return 1;
        }
    }
    return 0;
}
/* the host's class has to take the vehicle, as the original's vehicle page has it */
static int guest_vehicle_fits(void) { if (!has_rules()) return 1; int id[8]; const char* key[8]; const int n = events_classes(chosen_type()->type_id, chosen_vehicle_type(), id, key, 8); for (int i = 0; i < n; i++) if (id[i] == g_choice.vehicle_class) return 1; return !n; }
static void choice_vehicle(void) { /* the profile's own rider on its last equipped bike is left to the game (as before); anything else is equipped */
    if (!g_nvehicles) return; const gar_rider* rider = &g_riders[g_rider_i]; const gar_vehicle* v = &g_vehicles[g_veh_i];
    g_choice.equip = rider->id >= 0 || v->id != events_last_vehicle(); g_choice.vehicle_owner = rider->id >= 0 ? 4 : 0; g_choice.vehicle_id = v->id; g_choice.gear_set = rider->id >= 0 ? rider->gear_set : 0;
}
static void sessions_input(unsigned pressed) {
    net_look(&g_net); g_net_note = NULL;
    if (g_net_mode == 2 && in_session() && g_net.has_event) { if (guest_event()) { g_gar_event = -1; leave(P_VEHICLE); } else { net_leave(); g_net_mode = 0; g_net_bad = 1; } return; }
    if (g_net_mode == 2 && g_net.state == PH_LOBBY && g_net.error[0]) g_net_mode = 0;
    const int count = g_net.state == PH_LOBBY ? g_net.nrooms : 0, d = pressed & UI_DOWN ? 1 : pressed & UI_UP ? -1 : 0; if (d && g_session_i + d >= 0 && g_session_i + d <= count) { g_session_i += d; sfx_ui("UpDownDirectional"); }
    if (pressed) g_net_bad = 0;
    if (pressed & UI_ACCEPT) {
        if (g_net.state != PH_LOBBY || g_net_mode) sfx_ui("DirectionalFail"); else if (g_session_i >= count) { sfx_ui("Accept"); g_net_mode = 1; leave(P_CREATE); }
        else if (!g_net.rooms[g_session_i].open || g_net.rooms[g_session_i].players >= g_net.rooms[g_session_i].max) sfx_ui("DirectionalFail"); else { sfx_ui("Accept"); g_net_mode = 2; net_join(g_net.rooms[g_session_i].name); }
    } else if (pressed & UI_BACK) { sfx_ui("Back"); g_net_mode = 0; net_stop(); leave(P_MULTI); }
    sessions_format();
}
static int lobby_input(unsigned pressed) {
    net_look(&g_net); if (in_session()) g_net_was = 1; if (g_net.begun) { g_net_was = 0; sessions_format(); return UI_RACE; }
    if (g_net.state == PH_FAILED || (g_net_was && !in_session())) { g_net_was = 0; leave(P_SESSIONS); return UI_STAY; }
    if (pressed & UI_ACCEPT) { if (g_net.host == g_net.me && all_ready()) { sfx_ui("Accept"); net_begin(); } else sfx_ui("DirectionalFail"); }
    else if (pressed & UI_BACK) { sfx_ui("Back"); g_net_was = 0; net_leave(); leave(P_SESSIONS); }
    sessions_format(); return UI_STAY;
}
/* on the pages between joining and the lobby: the session may end meanwhile, or the host begin without us */
static int guest_lost(void) { if (!g_net_mode) return 0; net_look(&g_net); if (g_net.state != PH_FAILED && (g_net_mode == 1 || (in_session() && !g_net.begun))) return 0; leave(P_SESSIONS); return 1; }
/* ---- Create Session: the original's popup (SessionCreationPopup.lyr). One event at a time: its further events and their locations are not offered ---- */
static layer* g_create; static int g_create_row, g_create_type, g_create_place, g_create_time, g_create_class, g_create_nclass, g_create_id[16]; static const char* g_create_key[16]; static ev_location g_create_places[64]; static int g_create_nplaces; static ev_durations g_create_times;
static const struct { const char *row, *list; } CREATE[5] = {{"Session Setting Container 1", "Event Type"}, {"Session Setting Container 2", "Number of Events"}, {"Session Setting Container 3", "Session Event Duration"}, {"Session Setting Container 4", "Vehicle Class"}, {"Location Container 1", "Location 1"}};
static void create_type(void) { /* what the event type offers */
    int n; const ev_type* t = &events_types_online(&n)[g_create_type]; const int all = events_locations(t->type_id, g_create_places, 64); g_create_nplaces = 0; for (int i = 0; i < all; i++) if (gfx_track_here(g_create_places[i].level)) g_create_places[g_create_nplaces++] = g_create_places[i];
    events_durations(t->type_id, &g_create_times); g_create_time = g_create_times.n > 1; g_create_place = g_create_class = g_create_nclass = 0; if (!strcmp(t->activity, "FreeRide")) { g_create_times.n = 0; return; }
    static gar_rider who[256]; const int riders = events_riders(t->type_id, who, 256);
    for (int w = 0; w < riders; w++) { gar_type types[16]; const int m = events_rider_types(t->type_id, who[w].id, types, 16); for (int k = 0; k < m; k++) { int id[8]; const char* key[8]; const int c = types[k].locked ? 0 : events_classes(t->type_id, types[k].id, id, key, 8); for (int j = 0; j < c; j++) { int q = 0; while (q < g_create_nclass && g_create_id[q] != id[j]) q++; if (q == g_create_nclass && q < 16) { g_create_id[q] = id[j]; g_create_key[g_create_nclass++] = key[j]; } } } }
}
static int create_count(int row) { int n; if (row == 0) { events_types_online(&n); return n; } return row == 1 ? 1 : row == 2 ? g_create_times.n : row == 3 ? g_create_nclass : g_create_nplaces; }
static int* create_value(int row) { static int one; return row == 0 ? &g_create_type : row == 2 ? &g_create_time : row == 3 ? &g_create_class : row == 4 ? &g_create_place : &one; }
static void create_format(void) {
    node *r = g_create->root, *list = named(r, "Session Setting List"); int n; const ev_type* t = &events_types_online(&n)[g_create_type]; char s[64];
    for (int i = 0; i < 5; i++) {
        node *row = named(r, CREATE[i].row), *values = row ? named(row, CREATE[i].list) : NULL, *x = values && values->nkids ? values->kids[0] : NULL; if (!x) continue; for (int k = 0; list && k < list->nkids; k++) if (list->kids[k] == row && i == g_create_row) list->list_index = k; values->list_index = 0; if (values->nkids > 1) values->kids[1]->visible = 0;
        if (i == 0) { char up[24]; int k = 0; do up[k] = (char)toupper((unsigned char)t->activity[k]); while (up[k++]); snprintf(s, sizeof s, "STR_MXACTIVITYTYPE_%s", up); set_text(x, s); } else if (i == 1) say_in(x, "1");
        else if (i == 2) { if (!g_create_times.n) { say_in(x, ""); continue; } const int v = g_create_times.value[g_create_time]; char number[12]; const int k = snprintf(number, sizeof number, "%d ", v); say_in(x, number); localised(v > 1 ? g_create_times.plural : g_create_times.singular, x->text + k, TEXT_MAX - k); text_resize(x); }
        else if (i == 3) set_text(x, g_create_nclass ? g_create_key[g_create_class] : "STR_EMPTY");
        else { const char* key = g_create_nplaces ? events_title_key(g_create_places[g_create_place].store_product) : NULL; set_text(x, key ? key : "STR_EMPTY"); }
    }
    for (int i = 2; i <= 5; i++) { char name[32]; snprintf(name, sizeof name, "Location Container %d", i); set_shown(r, name, 0); } set_shown(r, "DLCImage", 0);
    node *arrows = named(r, "Arrows Container"), *row = named(r, CREATE[g_create_row].row); const int v = *create_value(g_create_row), c = create_count(g_create_row); if (arrows && row) arrows->y = row->y; set_shown(arrows, "Left Arrow", v > 0); set_shown(arrows, "Right Arrow", v < c - 1);
    if (g_create_nplaces) set_picture(r, "Event Image", g_create_places[g_create_place].poster);
}
static void create_enter(void) { header("STR_ONLINE"); legend(NULL, NULL, NULL, NULL); static int filled; if (!filled++) create_type(); g_create_row = 0; play(g_create, "LayerIn", g_create->root); create_format(); }
static void create_input(unsigned pressed) {
    const int up = pressed & UI_DOWN ? 1 : pressed & UI_UP ? -1 : 0, side = pressed & UI_RIGHT ? 1 : pressed & UI_LEFT ? -1 : 0;
    if (up && g_create_row + up >= 0 && g_create_row + up < 5) { g_create_row += up; sfx_ui("UpDownDirectional"); }
    if (side) { int* v = create_value(g_create_row); if (*v + side >= 0 && *v + side < create_count(g_create_row)) { *v += side; if (!g_create_row) create_type(); sfx_ui("LeftRightDirectional"); } else sfx_ui("DirectionalFail"); }
    if (pressed & UI_BACK) { sfx_ui("Back"); leave(P_SESSIONS); }
    else if (pressed & UI_ACCEPT) {
        if (!g_create_nplaces) sfx_ui("DirectionalFail");
        else {
            sfx_ui("Accept"); int n; const ev_type* t = &events_types_online(&n)[g_create_type]; const ev_location* l = &g_create_places[g_create_place]; events_default_choice(t, l, &g_choice); if (g_create_times.n) g_choice.duration = g_create_times.value[g_create_time]; if (g_create_nclass) g_choice.vehicle_class = g_create_id[g_create_class]; g_choice.ai_skill = 0;
            const net_event e = {g_choice.type_id, g_choice.location_id, g_choice.track_id, g_choice.duration, g_choice.vehicle_class}; g_event_row.index = g_create_type; g_nplaces = events_locations(t->type_id, g_places, 64); net_host(&e); g_gar_event = -1; leave(P_VEHICLE);
        }
    }
    create_format();
}
static void online_load_pages(void) { g_multi = layer_load("MultiPlayerSelectMenu.lyr"); g_sessions = layer_load("NetworkSessionSearch.lyr"); g_create = layer_load("SessionCreationPopup.lyr"); g_multi_list = named(g_multi->root, "MultiPlayer Menu List"); if (g_multi_list) g_multi_list->list_index = 0; set_shown(g_sessions->root, "Scrollbar", 0); }
