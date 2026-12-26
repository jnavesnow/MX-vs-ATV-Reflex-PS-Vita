/* ---- after the finish (InGame pages PostEventResults then PostEventMenu; a single-player race: CONTINUE, RESTART) ---- */
static layer *g_results, *g_after;
static int g_results_page; /* 0 the table, 1 the menu */

static int g_offer, g_after_row[3], g_nafter; /* its rows: 0 Continue, 1 Restart, 2 Save Replay */
static node* node_copy(const node* n, node* parent) { node* o = malloc(sizeof *o); *o = *n; o->parent = parent; o->kids = calloc(n->nkids + 1, sizeof *o->kids); for (int i = 0; i < n->nkids; i++) o->kids[i] = node_copy(n->kids[i], o); return o; }
static void after_rows(void) {
    static const char* const say[4] = {"", "Save Replay", "Replay Saved", "Not Saved: No Room"}; node* list = named(g_after->root, "NavListContainer"); g_nafter = 0; g_after_row[g_nafter++] = 0; if (!g_no_restart) g_after_row[g_nafter++] = 1; if (g_offer) g_after_row[g_nafter++] = 2;
    for (int i = 0; list && i < list->nkids; i++) { node* t = named(list->kids[i], "Text"); list->kids[i]->visible = i < g_nafter && t; if (i < g_nafter && t) set_text(t, g_after_row[i] == 2 ? say[g_offer] : g_after_row[i] ? "STR_RESTART_GAME" : "STR_CONTINUE"); }
}
void ui_replay_offer(int state) { g_offer = state; if (g_after) after_rows(); }
static void results_load(void) {
    g_results = layer_load("PostEventResults.lyr");
    g_after = layer_load("PostEventMenu.lyr");
    set_shown(g_after->root, "Veto Container", 0);
    set_shown(g_after->root, "OnlineSkillLevelPopup", 0);
    node* list = named(g_after->root, "NavListContainer");
    if (list && list->nkids == 2) { /* room for a third row, as far below the second as that is below the first */
        node** kids = realloc(list->kids, 3 * sizeof *kids); if (kids) { list->kids = kids; node* k = node_copy(kids[1], list); k->y += kids[1]->y - kids[0]->y; kids[2] = k; list->nkids = 3; }
    }
    after_rows();
}
static void cell(node* in, const char* name, const char* s) {
    node* n = in ? named(in, name) : NULL;
    if (n && n->type == N_TEXT && !strncmp(s, "STR_", 4)) set_text(n, s); /* a trick's name */
    else if (n) say_in(n, s);
}
/* the rows in view; up and down move through a longer field */
static ui_results g_table;
static int g_table_top;
static void results_rows(void) {
    const ui_results* r = &g_table;
    node* list = named(g_results->root, "ResultsList");
    for (int i = 0; list && i < list->nkids; i++) {
        node* item = list->kids[i];
        const int d = g_table_top + i;
        item->visible = d < r->rows;
        if (d >= r->rows) continue;
        char place[8];
        snprintf(place, sizeof place, "%d", r->row[d].index + 1);
        cell(item, "IndexColumn", place);
        cell(item, "PlayerNameColumn", r->row[d].name[0] ? r->row[d].name : "Player");
        for (int c = 0; c < 3; c++) {
            char name[16];
            snprintf(name, sizeof name, "Column%d", c);
            cell(item, name, c < r->columns ? r->row[d].cell[c] : "");
        }
        if (r->row[d].local) list->list_index = i;
    }
}
void ui_results_open(const ui_results* r) {
    if (!g_results) return;
    g_results_page = 0;
    node* art = named(g_results->root, "BackgroundArt");
    cell(art, "PlayerNameColumn", "");
    for (int c = 0; c < 3; c++) {
        char name[16];
        snprintf(name, sizeof name, "Column%d", c);
        node* n = art ? named(art, name) : NULL;
        if (!n) continue;
        if (c < r->columns) set_text(n, r->title[c]);
        else say_in(n, "");
    }
    g_table = *r;
    /* begin where the player's row shows */
    g_table_top = 0;
    node* list = named(g_results->root, "ResultsList");
    for (int i = 0; list && i < r->rows; i++)
        if (r->row[i].local && i >= list->nkids) g_table_top = i - list->nkids + 1;
    results_rows();
    play(g_results, "Intro", g_results->root);
    legend(NULL, NULL, NULL, "STR_CONTINUE");
}
void ui_results_update(const ui_results* r) { g_table = *r; results_rows(); }
static ui_results g_then;
void ui_results_then(const ui_results* r) { g_then = *r; }
void ui_no_restart(void) {
    g_no_restart = 1; after_rows(); if (g_pause_list && g_pause_list->nkids > 1) g_pause_list->kids[1]->visible = 0;
}
void ui_online(void) { ui_no_restart(); }
/* before a career's race: what it is about (RulesPopup.lua). Which ones are not to be shown again: `seen`, a bit each */
static layer* g_rules_page; static int* g_rules_seen; static int g_rules_bit;
int ui_rules_open(const char* type, int* seen) {
    static const struct { const char *type, *key; int format; } R[] = {{"Freestyle", "FREESTYLE", 1}, {"Freeride", "FREERIDE"}, {"SectionRace", "SECTIONRACE"}, {"Faceoff", "FACEOFF"}, {"Eliminator", "ELIMINATION"}, {"Overtake", "OVERTHROW"},
        {"Outrun", "OUTRUNNER"}, {"Rival", "RIVAL"}, {"Heat", "HEAT", 1}, {"LCQ", "HEAT_LCQ", 1}, {"HeatMainEvent", "HEAT_MAIN", 1}, {"Moto", "MOTO", 1}};
    for (unsigned i = 0; i < sizeof R / sizeof *R; i++) {
        if (strcmp(type, R[i].type) || *seen >> i & 1) continue;
        g_rules_seen = seen; g_rules_bit = 1 << i; node* r = (g_rules_page = layer_load("RulesPopup.lyr"))->root; node* t; char key[64];
        snprintf(key, sizeof key, "STR_RULE_TITLE_%s", R[i].key); if ((t = named(r, "TitleText"))) set_text(t, key);
        snprintf(key, sizeof key, "STR_RULE_DESCRIPTION_%s", R[i].key); if ((t = named(r, "MessageText"))) t->resize = 0, set_text(t, key); /* it wraps in its box */
        glyph_for(named(r, "AcceptButtonImage"), "Xenon_Controller_Button_1"); glyph_for(named(r, "ToggleButtonImage"), "Xenon_Controller_Button_3");
        snprintf(key, sizeof key, "STR_RULE_FORMAT_%s", R[i].key); if ((t = named(r, "FormatText"))) { t->visible = R[i].format; if (R[i].format) set_text(t, key); }
        sfx_ui("PopupShow"); return 1;
    }
    return 0;
}
int ui_rules_frame(unsigned pressed, float dt) {
    g_clock += dt; tick(g_rules_page, dt); overlay_begin(); draw_layer(g_rules_page); flush(); ui_overlay_done();
    if (pressed & UI_TOGGLE) *g_rules_seen |= g_rules_bit, settings_save();
    if (!(pressed & (UI_ACCEPT | UI_TOGGLE))) return 0;
    sfx_ui("Accept"); return 1;
}
/* the original's network messages' place (NetworkOverlay) */
void ui_waiting(const char* key) {
    static layer* l; if (!l) { l = layer_load("NetworkOverlay.lyr"); node* n = named(l->root, "Message 0"); node* t = n ? named(n, "Text") : NULL; if (t) set_text(t, key); }
    overlay_begin(); draw_layer(l); flush(); ui_overlay_done();
}
int ui_results_frame(unsigned pressed, float dt) {
    if (!g_results) return PAUSE_QUIT;
    int out = PAUSE_STAY;
    node* list = named(g_after->root, "NavListContainer");
    g_clock += dt;
    if (!g_results_page) {
        node* table = named(g_results->root, "ResultsList");
        const int move = pressed & UI_DOWN ? 1 : pressed & UI_UP ? -1 : 0;
        if (table && move && g_table_top + move >= 0 && g_table_top + move + table->nkids <= g_table.rows) {
            g_table_top += move;
            results_rows();
            sfx_ui("UpDownDirectional");
        }
        if (pressed & (UI_ACCEPT | UI_START) && g_then.rows) {
            static ui_results next;
            next = g_then;
            g_then.rows = 0;
            sfx_ui("Accept");
            ui_results_open(&next);
        } else if (pressed & (UI_ACCEPT | UI_START)) {
            g_results_page = 1;
            sfx_ui("Accept");
            play(g_after, "Intro", g_after->root);
            legend(NULL, NULL, NULL, NULL);
            if (list) list->list_index = 0;
        }
    } else if (list) {
        const int d = pressed & UI_DOWN ? 1 : pressed & UI_UP ? -1 : 0;
        if (d && list->list_index + d >= 0 && list->list_index + d < g_nafter) { list->list_index += d; sfx_ui("UpDownDirectional"); }
        if (pressed & (UI_ACCEPT | UI_START)) { const int row = g_after_row[list->list_index]; if (row == 2 && g_offer != 1) sfx_ui("DirectionalFail"); else out = row == 2 ? PAUSE_SAVE : row ? PAUSE_RESTART : PAUSE_QUIT, sfx_ui("Accept"); }
    }
    layer* page = g_results_page ? g_after : g_results;
    tick(page, dt);
    tick(g_legend, dt);
    overlay_begin();
    draw_layer(page);
    if (!g_results_page) draw_layer(g_legend);
    flush();
    ui_overlay_done();
    return out;
}
