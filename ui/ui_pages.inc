/* ---- the pages: FrontEndPageGraph's pages, their layers' Lua scripts by hand (after OpenReflex's FrontEndScripts.cs) ---- */
static layer *g_background, *g_title, *g_menu, *g_legend, *g_header, *g_loading, *g_events, *g_locations;
enum { P_TITLE, P_MENU, P_EVENTS, P_LOCATIONS, P_VEHICLE, P_GARAGE, P_RIDER, P_RIDES, P_PARTS, P_CAREER, P_SERIES, P_REWARDS, P_MULTI, P_SESSIONS, P_LOBBY, P_CREATE, P_OPTIONS, P_REPLAYS, P_MOTOCARD, P_TRICKS };
static layer *g_replays, *g_motocard, *g_stunt_page; static void replays_enter(void); static void motocard_enter(void); static void tricks_enter(void);
static int g_net_mode; /* ui_online.inc */
static int g_page, g_next = -1;
static float g_wait;
static node* g_list;
static const char* const ITEMS[4] = {"Arcade", "Career", "Multiplayer", "Motocard"};

/* a KeyMap image shows the pad's button: BaseLocalized "ControllerButtons" */
static void glyph_for(node* n, const char* sprite_name) {
    if (!n) return;
    const fmt_package* p = package("BaseLocalized.ENG");
    material m; char name[48];
    /* the same atlas has the PlayStation's buttons, by the same numbers */
    if (!strncmp(sprite_name, "Xenon_", 6)) { snprintf(name, sizeof name, "PS3_%s", sprite_name + 6); sprite_name = name; }
    if (p && sprite(p, sprite_name, &m)) {
        const float k = n->w / m.w < n->h / m.h ? n->w / m.w : n->h / m.h;
        n->mat = m;
        /* the glyph keeps its shape inside the slot */
        n->w = m.w * k; n->h = m.h * k;
    }
}
static void legend_button(const char* which, const char* glyph_name, const char* label, float x) {
    char name[32];
    snprintf(name, sizeof name, "%sContainer", which);
    node* c = named(g_legend->root, name);
    if (!c) return;
    c->visible = label != NULL;
    if (!label) return;
    c->x = x;
    snprintf(name, sizeof name, "%sButton", which);
    glyph_for(named(c, name), glyph_name);
    node* t = named(c, "Text");
    if (t) set_text(t, label);
    char in[24];
    snprintf(in, sizeof in, "%c%sIn", which[0] - 32, which + 1);
    play(g_legend, in, g_legend->root);
}
/* the labels of the five legend slots, NULL to hide one */
static void legend(const char* back, const char* toggle, const char* misc, const char* start) {
    legend_button("accept", NULL, NULL, 0);
    legend_button("back", "Xenon_Controller_Button_2", back, 0);
    legend_button("toggle", "Xenon_Controller_Button_3", toggle, 200);
    legend_button("misc", "Xenon_Controller_Button_4", misc, 400);
    legend_button("start", "Xenon_Controller_Button_7", start, 600);
    node* dev = named(g_legend->root, "devContainer");
    if (dev) dev->visible = 0;
}

static void set_header(node* n, const char* k) {
    if (!strcmp(n->name, "Header Text")) set_text(n, k);
    for (int i = 0; i < n->nkids; i++) set_header(n->kids[i], k);
}
static void header(const char* k) {
    set_header(g_header->root, k);
    play(g_header, "In", g_header->root);
}

/* ---- the main menu ---- */
static void focus_item(int i, int old) {
    char name[32];
    if (old >= 0 && old != i) {
        snprintf(name, sizeof name, "%s_Focused", ITEMS[old]);
        stop(g_menu, name, g_menu->root);
        snprintf(name, sizeof name, "%s_Unfocused", ITEMS[old]);
        play(g_menu, name, g_menu->root);
    }
    snprintf(name, sizeof name, "%s_Unfocused", ITEMS[i]);
    stop(g_menu, name, g_menu->root);
    snprintf(name, sizeof name, "%s_Focused", ITEMS[i]);
    play(g_menu, name, g_menu->root);
}

/* ---- posters ---- */
static struct { int icon; material m; } g_icons[128];
static int g_nicons;
static material named_material(const char* database, const char* package_name, const char* asset) {
    material m = {0, 0, 0, 1, 1, 0, 0};
    if (fmt_install_has_db(g_in, database)) {
        const fmt_database* db = fmt_install_db(g_in, database);
        const fmt_package* p = db ? fmt_db_package(db, package_name) : NULL;
        if (p && !(!strcasecmp(database, "MXUI") && sprite(p, asset, &m))) {
            const fmt_asset* a = fmt_package_find(p, asset, "texture");
            if (a) m = texture(a);
        }
    }
    return m;
}
/* Icon table row -> the picture: a sprite of the package's atlas in MXUI, else a texture of that name */
static material icon_material(int icon) {
    material m = {0, 0, 0, 1, 1, 0, 0};
    for (int i = 0; i < g_nicons; i++)
        if (g_icons[i].icon == icon) return g_icons[i].m;
    const char *database, *package_name, *asset;
    if (events_icon(icon, &database, &package_name, &asset)) m = named_material(database, package_name, asset);
    if (!m.tex) say("menu icon %d not found", icon);
    if (g_nicons < 128) { g_icons[g_nicons].icon = icon; g_icons[g_nicons++].m = m; }
    return m;
}
static void set_picture(node* container, const char* name, int icon) {
    node* n = container ? named(container, name) : NULL;
    if (n) n->mat = icon_material(icon);
}
static void set_shown(node* in, const char* name, int shown) {
    node* n = in ? named(in, name) : NULL;
    if (n) n->visible = shown;
}

/* a UIScrollingDynamicListContainer of poster slots: the focused entry is drawn by "FocusedItem" at the slot at x = 0 */
typedef struct { node* list; int focus_slot, index, n; float t, from, spacing; } row_of_posters;
static void posters_init(row_of_posters* r, node* list) {
    r->list = list;
    r->t = 1;
    r->focus_slot = list->nkids / 2;
    for (int i = 0; i < list->nkids; i++)
        if (fabsf(list->kids[i]->x) < 0.5f) r->focus_slot = i;
    r->spacing = list->nkids > 1 ? (list->kids[list->nkids - 1]->x - list->kids[0]->x) / (list->nkids - 1) : 200;
}
static int posters_move(row_of_posters* r, unsigned pressed) {
    const int d = pressed & UI_RIGHT ? 1 : pressed & UI_LEFT ? -1 : 0;
    if (!d || r->index + d < 0 || r->index + d >= r->n) return 0;
    r->index += d;
    r->from = d * r->spacing;
    r->t = 0;
    return 1;
}
static void posters_tick(row_of_posters* r, float dt) {
    if (r->t < 1) r->t = r->t + dt / 0.15f < 1 ? r->t + dt / 0.15f : 1;
    const float u = 1 - r->t;
    r->list->ax = r->from * u * u * u * u * u; /* quintic ease-out */
}

/* ---- Event Select (EventSelect.lua) ---- */
static const char* const DESCRIPTIONS[7] = {"STR_FREERIDE", "STR_NATIONAL", "STR_SUPERCROSS", "STR_TERRACROSS", "STR_FREESTYLE", "STR_POWERCROSS", "STR_WAYPOINT"};
static row_of_posters g_event_row, g_location_row;

static void events_format(void) {
    int n;
    const ev_type* t = events_types(&n);
    node* r = g_events->root;
    for (int s = 0; s < g_event_row.list->nkids; s++) {
        node* slot = g_event_row.list->kids[s];
        const int d = g_event_row.index + s - g_event_row.focus_slot;
        slot->visible = d >= 0 && d < n && s != g_event_row.focus_slot;
        if (!slot->visible) continue;
        set_picture(slot, "Event Image", t[d].icon);
        set_shown(slot, "NewImage", 0);
    }
    const int i = g_event_row.index;
    node* focused = named(r, "FocusedItem");
    set_picture(focused, "Event Image", t[i].icon);
    set_shown(focused, "NewImage", 0);
    char key[64], upper[24];
    for (int k = 0;; k++)
        if (!(upper[k] = (char)toupper((unsigned char)t[i].activity[k]))) break;
    int which = 0;
    for (int k = 0; k < 7; k++)
        if (!strncasecmp(DESCRIPTIONS[k] + 4, t[i].activity, strlen(DESCRIPTIONS[k] + 4))) which = k;
    node* x;
    snprintf(key, sizeof key, "STR_MXACTIVITYTYPE_%s", upper);
    if ((x = named(r, "Event Title")) != NULL) set_text(x, key);
    snprintf(key, sizeof key, "%s_DESCRIPTION", DESCRIPTIONS[which]);
    if ((x = named(r, "Event Description")) != NULL) set_text(x, key);
    snprintf(key, sizeof key, "%s_VEHICLES", DESCRIPTIONS[which]);
    if ((x = named(r, "Vehicle Text")) != NULL) set_text(x, key);
    set_shown(r, "Left Arrow", i > 0);
    set_shown(r, "Right Arrow", i < n - 1);
    play(g_events, "FocusedItem_Changed", g_events->root);
}

/* ---- Location Select (LocationSelect.lua) ---- */
static ev_location g_places[64];
static int g_nplaces, g_rules, g_rule_row, g_duration, g_class, g_nclasses, g_class_id[8];
static const char* g_class_key[8];
static ev_durations g_durations;
static ev_choice g_choice;

/* the original's AI list on this page (LocationSelect.lua: AIDifficulty), Amateur to start with */
static const struct { int skill; const char* key; } AI_SKILLS[5] = {
    {0, "STR_AI_NONE"}, {80, "STR_AI_LEVEL1"}, {95, "STR_AI_LEVEL2"}, {105, "STR_AI_LEVEL3"}, {120, "STR_AI_LEVEL4"}};
static int g_ai = -1; /* -1: the player has not touched it */

static const ev_type* chosen_type(void) {
    int n;
    return &events_types(&n)[g_event_row.index];
}
static int has_rules(void) { return strcmp(chosen_type()->activity, "FreeRide") != 0; }

/* a rules row: its value, and the arrows that say which way it can go */
static void rule(const char* container, const char* list, const uint16_t* value, const char* key, int index, int n) {
    node* c = named(g_locations->root, container);
    node* l = c ? named(c, list) : NULL;
    node* text = l ? named(l, "Text") : NULL;
    if (text) {
        if (key) set_text(text, key);
        else {
            int i = 0;
            for (; value[i] && i < TEXT_MAX - 1; i++) text->text[i] = value[i];
            text->text[i] = 0;
        }
    }
    set_shown(c, "LeftArrow", n > 1 && index > 0);
    set_shown(c, "RightArrow", n > 1 && index < n - 1);
}
/* their races are recorded ahead of time: only what there is a recording of can be chosen */
static int ai_index(void);
static int ai_here(int k) {
    ev_choice c; if (!g_nplaces) return 0; events_default_choice(chosen_type(), &g_places[g_location_row.index], &c);
    return gfx_ai_here(c.activity, c.level, c.track_id, g_nclasses ? g_class_id[g_class] : c.vehicle_class, AI_SKILLS[k].skill, g_durations.n ? g_durations.value[g_duration] : 1);
}
static int ai_step(int side) { for (int k = ai_index() + side; k >= 0 && k < 5; k += side) if (!k || ai_here(k)) return k; return ai_index(); }
static int ai_index(void) {
    return g_ai > 0 && ai_here(g_ai) ? g_ai : 0; /* riding alone unless asked otherwise */
}
static void rules_format(void) {
    uint16_t value[64] = {0};
    if (g_durations.n) {
        const int v = g_durations.value[g_duration];
        char number[16];
        snprintf(number, sizeof number, "%d ", v);
        int k = 0;
        for (; number[k]; k++) value[k] = (uint8_t)number[k];
        localised(v > 1 ? g_durations.plural : g_durations.singular, value + k, 64 - k);
    }
    rule("EventDurationContainer", "EventDurationList", value, NULL, g_duration, g_durations.n);
    rule("AISkillListContainer", "AISkillList", NULL, AI_SKILLS[ai_index()].key, ai_step(-1) != ai_index(), 1 + (ai_step(-1) != ai_index()) + (ai_step(1) != ai_index()));
    rule("VehicleClassContainer", "VehicleClassList", value, g_nclasses ? g_class_key[g_class] : "STR_EMPTY", g_class, g_nclasses);
}
static void locations_format(void) {
    node* r = g_locations->root;
    for (int s = 0; s < g_location_row.list->nkids; s++) {
        node* slot = g_location_row.list->kids[s];
        const int d = g_location_row.index + s - g_location_row.focus_slot;
        slot->visible = d >= 0 && d < g_nplaces && s != g_location_row.focus_slot;
        if (!slot->visible) continue;
        set_picture(slot, "Location Image", g_places[d].poster);
        set_shown(slot, "NewImage", 0);
        set_shown(slot, "LockImage", 0);
        set_shown(slot, "DLCImage", 0);
    }
    node* focused = named(r, "FocusedItem");
    node *name = named(r, "Location Name"), *about = named(r, "Location Description");
    if (focused) focused->visible = g_nplaces > 0;
    if (!g_nplaces) return;
    const ev_location* p = &g_places[g_location_row.index];
    set_picture(focused, "Location Image", p->poster);
    set_shown(focused, "NewImage", 0);
    set_shown(focused, "LockImage", 0);
    set_shown(focused, "DLCImage", 0);
    const char* key = events_title_key(p->store_product);
    if (name) set_text(name, key ? key : p->level);
    key = p->description != -1 ? events_string_key(p->description) : NULL;
    if (about) set_text(about, key ? key : "STR_EMPTY");
    set_picture(r, "Location Preview", p->preview);
    set_picture(r, "Track Preview", p->map);
    if (!g_rules) {
        set_shown(named(r, "DirectionalArrows"), "Left Arrow", g_location_row.index > 0);
        set_shown(named(r, "DirectionalArrows"), "Right Arrow", g_location_row.index < g_nplaces - 1);
    }
    play(g_locations, "FocusedItem_Changed", g_locations->root);
}
static void locations_legend(void) { legend("STR_BACK", has_rules() ? g_rules ? "STR_LOCATION" : "STR_RULES" : NULL, "STR_LOCATION_PREVIEW", NULL); }
static void rules_focus(int on) {
    node* rules = named(g_locations->root, "RulesContainer");
    g_rules = on;
    g_location_row.list->focused = !on;
    if (rules) rules->focused = on;
    set_shown(named(g_locations->root, "DirectionalArrows"), "Left Arrow", !on && g_location_row.index > 0);
    set_shown(named(g_locations->root, "DirectionalArrows"), "Right Arrow", !on && g_location_row.index < g_nplaces - 1);
    locations_legend();
}

#include "ui_options.inc"
#include "ui_vehicle.inc"
#include "ui_garage.inc"
#include "ui_career.inc"
static void leave(int page);
#include "ui_online.inc"

static void every_text(node* n, const char* k) { if (n->type == N_TEXT) set_text(n, k); for (int i = 0; i < n->nkids; i++) every_text(n->kids[i], k); }
static void enter(int page) {
    g_page = page;
    if (page == P_MENU) {
        /* MainMenu.lua Start: the legend, the header. The Motocard is in MotoCareer here (Triangle), and Replays in its place */
        node* fourth = named(g_menu->root, "Motocard"); if (fourth) every_text(fourth, "REPLAYS");
        legend("STR_BACK", "STR_OPTIONS", "STR_GARAGE", "STR_QUIT"); /* the tutorials are films, which are not on the Vita */
        header("STR_MAINMENU");
        play(g_menu, "LayerIn", g_menu->root);
        if (g_list) focus_item(g_list->list_index, -1);
    } else if (page == P_EVENTS) {
        events_types(&g_event_row.n); if (g_event_row.index >= g_event_row.n) g_event_row.index = 0; /* a mini game was chosen online */
        legend("STR_BACK", NULL, NULL, NULL);
        header("STR_EVENT_SELECT");
        play(g_events, "LayerIn", g_events->root);
        events_format();
    } else if (page == P_LOCATIONS) {
        static int shown_type = -1, shown_vehicle = -1;
        const ev_type* t = chosen_type();
        g_nplaces = events_locations(t->type_id, g_places, 64);
        g_location_row.n = g_nplaces;
        if (shown_type != t->type_id || shown_vehicle != chosen_vehicle_type()) {
            shown_type = t->type_id;
            shown_vehicle = chosen_vehicle_type();
            g_location_row.index = 0;
            events_durations(t->type_id, &g_durations);
            g_duration = g_durations.n > 1 ? 1 : 0;
            g_nclasses = has_rules() ? events_classes(t->type_id, chosen_vehicle_type(), g_class_id, g_class_key, 8) : 0;
            g_class = 0;
        }
        header("STR_LOCATION_SELECT");
        play(g_locations, "LayerIn", g_locations->root);
        set_shown(g_locations->root, "RulesContainer", has_rules());
        set_shown(g_locations->root, "Location Preview", 1);
        set_shown(g_locations->root, "Track Preview", 0);
        g_rule_row = 0;
        node* list = named(g_locations->root, "RulesList");
        if (list) list->list_index = 0;
        rules_focus(0);
        rules_format();
        locations_format();
    } else if (page == P_OPTIONS) {
        options_enter();
    } else if (page == P_VEHICLE) {
        vehicle_enter();
    } else if (page == P_GARAGE) {
        garage_enter();
    } else if (page == P_RIDER) {
        wardrobe_enter();
    } else if (page == P_RIDES) {
        rides_enter();
    } else if (page == P_PARTS) {
        parts_enter();
    } else if (page == P_CAREER) {
        career_enter();
    } else if (page == P_SERIES) {
        series_enter();
    } else if (page == P_REWARDS) {
        rewards_enter();
    } else if (page == P_MULTI) {
        multi_enter();
    } else if (page == P_CREATE) {
        create_enter();
    } else if (page == P_REPLAYS) {
        replays_enter();
    } else if (page == P_MOTOCARD) {
        motocard_enter();
    } else if (page == P_TRICKS) {
        tricks_enter();
    } else if (page == P_SESSIONS || page == P_LOBBY) {
        sessions_enter();
    } else {
        play(g_title, "LayerIn", g_title->root);
    }
}
static layer* page_layer(int page) { return page == P_REPLAYS ? g_replays : page == P_MOTOCARD ? g_motocard : page == P_TRICKS ? g_stunt_page : page == P_OPTIONS ? g_options : page == P_PARTS ? g_customize : page == P_CREATE ? g_create : page == P_MULTI ? g_multi : page == P_SESSIONS || page == P_LOBBY ? g_sessions : page == P_MENU ? g_menu : page == P_EVENTS ? g_events : page == P_LOCATIONS ? g_locations : page == P_VEHICLE ? g_vehicle : page == P_GARAGE ? g_garage : page == P_RIDER ? g_wardrobe : page == P_RIDES ? g_rides : page == P_CAREER ? g_career : page == P_REWARDS ? g_rewards : page == P_SERIES ? g_series_page : g_title; }
static void leave(int page) {
    g_next = page;
    g_wait = 0.2333333f; /* the page's PageOut composite */
    play(page_layer(g_page), "LayerOut", page_layer(g_page)->root);
    play(g_header, "Out", g_header->root);
}
