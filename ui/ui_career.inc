/* ---- MotoCareer: Race And Ride (RaceAndRide.lyr, the series groups), the group's series (RaceAndRideEvents.lyr) and the
 * start popup, after their Lua scripts ---- */
static layer *g_career, *g_series_page, *g_events_page, *g_free_page; /* the group's page: its events, or (RaceAndRideChallenges) the Free Rides */
static gar_series g_group[48], g_series[32];
static int g_ngroups, g_nseries_shown, g_group_product, g_asking, g_unfit_open; static layer* g_unfit; /* InvalidRaceRequirements.lyr */
static row_of_posters g_group_row, g_series_row;

static void series_medal(node* at, int placing) {
    set_shown(at, "Gold_ImageComponent", placing == 0);
    set_shown(at, "Silver_ImageComponent", placing == 1);
    set_shown(at, "Bronze_ImageComponent", placing == 2);
}
static void series_poster(node* at, const gar_series* s) {
    set_picture(at, "EventImage", s->icon);
    set_shown(at, "LockImage", s->locked);
    set_shown(at, "NewImage", 0);
    set_shown(at, "DLCImage", 0);
    series_medal(at, s->placing);
}
static void posters_fill(layer* l, row_of_posters* r, const gar_series* all, int n) {
    r->n = n;
    for (int s = 0; s < r->list->nkids; s++) {
        node* slot = r->list->kids[s];
        const int d = r->index + s - r->focus_slot;
        slot->visible = d >= 0 && d < n && s != r->focus_slot;
        if (slot->visible) series_poster(slot, &all[d]);
    }
    node* focused = named(l->root, "FocusedItem");
    if (focused) {
        focused->visible = n > 0;
        if (n) series_poster(focused, &all[r->index]);
    }
    set_shown(l->root, "Left Arrow", r->index > 0);
    set_shown(l->root, "Right Arrow", r->index < n - 1);
}
static void words(node* at, const char* name, const char* key) {
    node* t = named(at, name);
    if (t) set_text(t, key ? key : "STR_EMPTY");
}
static void career_format(void) {
    posters_fill(g_career, &g_group_row, g_group, g_ngroups);
    if (!g_ngroups) return;
    const gar_series* g = &g_group[g_group_row.index];
    node* r = g_career->root;
    words(r, "Title", g->key);
    char key[64];
    snprintf(key, sizeof key, "STR_SERIES_DESCRIPTION_%d", g->product);
    words(r, "Description", key);
    const int icon = events_product_icon(g->product);
    node* brand = named(r, "BrandImageIcon");
    if (brand) {
        brand->visible = icon >= 0;
        if (icon >= 0) brand->mat = icon_material(icon);
    }
    /* the group's series in the eight slots */
    static gar_series in[32];
    const int n = events_career_series(g->product, in, 32);
    for (int s = 0; s < 8; s++) {
        char name[8];
        snprintf(name, sizeof name, "Slot%d", s);
        node* slot = named(r, name);
        if (!slot) continue;
        const gar_series* e = s < n ? &in[s] : NULL;
        set_shown(slot, "Invalid", !e);
        set_shown(slot, "Locked", e && e->locked);
        set_shown(slot, "New", 0);
        set_shown(slot, "Bronze", e && e->placing == 2);
        set_shown(slot, "Silver", e && e->placing == 1);
        set_shown(slot, "Gold", e && e->placing == 0);
    }
    play(g_career, "FocusedItem_Changed", r);
}
static void free_medals(int series) {
    int medal[4]; const int n = events_medals(series, medal);
    for (int i = 0; i < 4; i++) {
        char name[16]; snprintf(name, sizeof name, "Challenge %d", i + 1); node* at = named(g_free_page->root, name); if (!at) continue;
        at->visible = i < n; set_shown(at, "Gold", i < n && medal[i] == 3); set_shown(at, "Silver", i < n && medal[i] == 2); set_shown(at, "Bronze", i < n && medal[i] == 1);
    }
}
static void series_format(void) {
    posters_fill(g_series_page, &g_series_row, g_series, g_nseries_shown);
    if (!g_nseries_shown) return;
    const gar_series* s = &g_series[g_series_row.index];
    node* r = g_series_page->root;
    words(r, "SeriesNameTextComponent", s->key); words(r, "LocationNameText", s->key);
    words(r, "AllowedVTTextComponent", s->class_key);
    words(r, "SeriesFormatTextComponent", s->format_key);
    if (g_series_page == g_free_page) free_medals(s->id);
    gar_series_event what = {-1, NULL};
    events_career_choice(s->id, NULL, &what);
    words(r, "LocationNameTextComponent", what.place_key);
    node* preview = named(r, "LocationImageComponent");
    if (preview) {
        preview->visible = what.preview >= 0;
        if (what.preview >= 0) preview->mat = icon_material(what.preview);
    }
    play(g_series_page, "FocusedItem_Changed", r);
}
static void career_enter(void) {
    g_ngroups = events_career_groups(g_group, 48);
    g_group_row.n = g_ngroups;
    if (g_group_row.index >= g_ngroups) g_group_row.index = 0;
    g_group_row.t = 1;
    g_group_row.list->ax = 0;
    legend("STR_BACK", "STR_GARAGE", "STR_MOTOCARD", NULL);
    header("STR_RACEANDRIDE");
    play(g_career, "LayerIn", g_career->root);
    career_format();
}
static void series_enter(void) {
    const int free_ride = g_group_product == 2904; g_series_page = free_ride ? g_free_page : g_events_page;
    node* list = named(g_series_page->root, "Event Select List"); if (list) posters_init(&g_series_row, list);
    g_nseries_shown = events_career_series(g_group_product, g_series, 32);
    g_series_row.n = g_nseries_shown;
    g_series_row.index = 0;
    g_series_row.t = 1;
    g_series_row.list->ax = 0;
    g_asking = 0;
    legend("STR_BACK", NULL, NULL, NULL);
    const gar_series* g = &g_group[g_group_row.index];
    header(g->key ? g->key : "STR_RACEANDRIDE");
    play(g_series_page, "LayerIn", g_series_page->root);
    series_format();
}
static void career_input(unsigned pressed) {
    if (posters_move(&g_group_row, pressed)) { sfx_ui("LeftRightDirectional"); career_format(); }
    else if (pressed & (UI_LEFT | UI_RIGHT)) sfx_ui("DirectionalFail");
    if (pressed & UI_ACCEPT && g_ngroups) {
        if (g_group[g_group_row.index].locked) sfx_ui("Locked");
        else { sfx_ui("Accept"); g_group_product = g_group[g_group_row.index].product; leave(P_SERIES); }
    } else if (pressed & UI_TOGGLE) { sfx_ui("Accept"); g_garage_from = P_CAREER; leave(P_GARAGE); }
    else if (pressed & UI_MISC) { sfx_ui("Accept"); leave(P_MOTOCARD); }
    else if (pressed & UI_BACK) { sfx_ui("Back"); leave(P_MENU); }
}
static void ask_to_start(void) {
    node* t = named(g_popup->root, "TitleText");
    if (t) set_text(t, "STR_START_EVENT_TITLE");
    node* m = named(g_popup->root, "MessageText");
    if (m) set_text(m, "STR_START_EVENT_MESSAGE");
    node* buttons = named(g_popup->root, "ButtonList");
    if (buttons) buttons->list_index = 0, buttons->focused = 1;
    play(g_popup, "PopupShow", g_popup->root);
    sfx_ui("PopupShow");
    g_asking = 1;
}
/* the vehicle ridden last is not one the series allows (InvalidRaceRequirements.lua: any of its buttons closes it) */
static void unfit_open(void) {
    static const char* const say[3][2] = {{"TitleText", "STR_INVALID_VEHICLEREQ_TITLE"}, {"MessageText", "STR_INVALID_VEHICLEREQ_MESSAGE"}, {"ButtonText", "STR_CONTINUE"}};
    if (!g_unfit) { g_unfit = layer_load("InvalidRaceRequirements.lyr"); if (!g_unfit) { sfx_ui("DirectionalFail"); return; } for (int i = 0; i < 3; i++) { node* t = named(g_unfit->root, say[i][0]); if (t) set_text(t, say[i][1]); } glyph_for(named(g_unfit->root, "ButtonImage"), "Xenon_Controller_Button_1"); }
    sfx_ui("PopupShow"); play(g_unfit, "PopupShow", g_unfit->root); g_unfit_open = 1;
}
static int series_input(unsigned pressed) {
    if (g_unfit_open) { if (pressed & (UI_ACCEPT | UI_BACK)) { sfx_ui("Back"); g_unfit_open = 0; } return UI_STAY; }
    if (g_asking) {
        node* buttons = named(g_popup->root, "ButtonList");
        const int side = pressed & UI_RIGHT ? 1 : pressed & UI_LEFT ? -1 : 0;
        if (buttons && side && buttons->list_index + side >= 0 && buttons->list_index + side <= 1) { buttons->list_index += side; sfx_ui("LeftRightDirectional"); }
        if (pressed & UI_ACCEPT && buttons && buttons->list_index == 0) {
            sfx_ui("Accept");
            if (events_career_choice(g_series[g_series_row.index].id, &g_choice, NULL)) return UI_RACE;
            g_asking = 0;
        } else if (pressed & (UI_ACCEPT | UI_BACK)) { sfx_ui("Back"); g_asking = 0; }
        return UI_STAY;
    }
    if (posters_move(&g_series_row, pressed)) { sfx_ui("LeftRightDirectional"); series_format(); }
    else if (pressed & (UI_LEFT | UI_RIGHT)) sfx_ui("DirectionalFail");
    if (pressed & UI_ACCEPT && g_nseries_shown) {
        const gar_series* s = &g_series[g_series_row.index];
        ev_choice unused;
        if (s->locked) sfx_ui("Locked");
        else if (g_series_page == g_free_page) { if (events_career_choice(s->id, &g_choice, NULL)) { sfx_ui("Accept"); return UI_RACE; } } /* it is not asked */
        else if (!s->fits) unfit_open();
        else if (!events_career_choice(s->id, &unused, NULL) || !gfx_field_here(&unused)) sfx_ui("DirectionalFail"); /* a format not built, or no recording */
        else ask_to_start();
    } else if (pressed & UI_BACK) { sfx_ui("Back"); leave(P_CAREER); }
    return UI_STAY;
}
/* what the series has brought (PostEventRewards.lyr, after its Lua): the prize, what it unlocked, the trophy */
static layer* g_rewards;
static int g_won_series, g_won_place;
static ev_rewards g_won;
static void rewards_enter(void) {
    node *r = g_rewards->root, *box[2] = {named(r, "CreditReward"), named(r, "SeriesReward")};
    number_text(r, "PrizeCredits", g_won.prize);
    number_text(r, "BonusCredits", g_won.bonus);
    number_text(r, "TotalCredits", g_won.prize + g_won.bonus);
    for (int i = 0; i < 8; i++) {
        char name[8];
        snprintf(name, sizeof name, "Item%d", i);
        node* t = named(r, name);
        if (!t) continue;
        t->visible = i < g_won.n;
        if (i < g_won.n) set_text(t, g_won.key[i]);
    }
    if (box[1]) box[1]->visible = g_won.n > 0;
    set_shown(r, "GoldTrophy", g_won.place == 0);
    set_shown(r, "SilverTrophy", g_won.place == 1);
    set_shown(r, "BronzeTrophy", g_won.place == 2);
    set_shown(r, "TrophyReward", g_won.place < 3);
    int shown = 0, at = 0;
    for (int i = 0; i < 2; i++) shown += box[i] && box[i]->visible;
    for (int i = 0; i < 2; i++) if (box[i] && box[i]->visible) box[i]->y = ++at * r->h / (shown + 1);
    legend(NULL, NULL, NULL, "STR_CONTINUE");
    header("STR_RACEANDRIDE");
    play(g_rewards, "Intro", r);
}
static void rewards_input(unsigned pressed) { if (pressed & (UI_START | UI_ACCEPT)) { sfx_ui("Accept"); leave(P_CAREER); } }
static void career_load(void) {
    g_rewards = layer_load("PostEventRewards.lyr");
    g_career = layer_load("RaceAndRide.lyr");
    g_events_page = g_series_page = layer_load("RaceAndRideEvents.lyr"); g_free_page = layer_load("RaceAndRideChallenges");
    node* list = g_career ? named(g_career->root, "Select List") : NULL;
    if (list) posters_init(&g_group_row, list);
}
