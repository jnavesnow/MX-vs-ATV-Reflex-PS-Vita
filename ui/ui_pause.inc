/* ---- the pause menu (InGame "PauseMenu.lyr", PauseMenu.lua): drawn over the held race picture. Beside the list the panel of the row that is chosen: the tricks (StuntPreview.lua), the options ---- */
#include "stunts.inc"
enum { NSTUNTS = sizeof STUNTS / sizeof *STUNTS };
static const struct { const char* key; int out; } PAUSE_ROWS[5] = {{"STR_RESUME_GAME", PAUSE_RESUME}, {"STR_RESTART_GAME", PAUSE_RESTART}, {"STR_STUNTS"}, {"STR_OPTIONS"}, {"STR_QUIT", PAUSE_QUIT}};
static node *g_pause_list, *g_pause_box, *g_stunt_panel, *g_opt_panel, *g_stunt_list; static int g_pause_row[5], g_npause, g_no_restart, g_pause_in, g_stunt, g_stunt_top; static opt_page g_held;

static void pause_rows(void) {
    g_npause = 0; for (int i = 0; i < 5; i++) if (i != 1 || !g_no_restart) g_pause_row[g_npause++] = i;
    for (int i = 0; i < g_pause_list->nkids; i++) { node* t = named(g_pause_list->kids[i], "Text"); g_pause_list->kids[i]->visible = i < g_npause; if (t && i < g_npause) set_text(t, PAUSE_ROWS[g_pause_row[i]].key); }
}
static void pause_load(void) {
    g_pause = layer_load("PauseMenu.lyr"); strings_load("InGame.ENG", "MXRaven_Stunts");
    static const char* const unused[] = {"FreerideContainer", "ChallengeContainer", "ChallengeEventContainer", "ChallengeInfoContainer", "PausePlayerList.component", "Controller Unplugged Text"};
    for (unsigned i = 0; i < sizeof unused / sizeof *unused; i++) set_shown(g_pause->root, unused[i], 0);
    g_pause_list = named(g_pause->root, "NavListContainer"); g_pause_box = named(g_pause->root, "PauseList"); g_opt_panel = named(g_pause->root, "PauseOptions.component"); g_stunt_panel = named(g_pause->root, "StuntPreview.component");
    if (g_opt_panel) options_make(&g_held, g_opt_panel, OPT_PAUSE, "ListBacking"); g_stunt_list = g_stunt_panel ? named(g_stunt_panel, "NavListContainer") : NULL;
}
static void stunts_format(void) {
    if (!g_stunt_list) return; const int rows = g_stunt_list->nkids; if (g_stunt < g_stunt_top) g_stunt_top = g_stunt; if (g_stunt >= g_stunt_top + rows) g_stunt_top = g_stunt - rows + 1; g_stunt_list->list_index = g_stunt - g_stunt_top;
    for (int i = 0; i < rows; i++) { node *k = g_stunt_list->kids[i], *t = named(k, "Text"), *p = named(k, "StuntGestureImage"); const int d = g_stunt_top + i; k->visible = d < NSTUNTS; if (d >= NSTUNTS) continue; if (t) set_text(t, STUNTS[d].key); char art[48]; snprintf(art, sizeof art, "Stunt_%s", STUNTS[d].key + 4); if (p) p->mat = material_named(art); }
    char tier[24]; snprintf(tier, sizeof tier, "STR_STUNT_TIER%d", STUNTS[g_stunt].tier); node *t = named(g_stunt_panel, "StuntTierComponent"), *bar = named(g_stunt_panel, "Scrollbar"), *s = bar ? named(bar, "Slider") : NULL; if (t) set_text(t, tier);
    if (s) { s->h = bar->h * rows / NSTUNTS; s->y = (bar->h - s->h) * g_stunt_top / (NSTUNTS - rows); }
}
/* 0: the list has the pad, 2 and 3: that row's panel */
static void pause_focus(int in) {
    const int row = g_pause_row[g_pause_list->list_index]; g_pause_in = in; if (g_pause_box) g_pause_box->focused = !in; if (g_opt_panel) g_opt_panel->focused = in == 3, g_opt_panel->visible = row == 3; if (g_stunt_panel) g_stunt_panel->focused = in == 2, g_stunt_panel->visible = row == 2;
    if (row == 3) options_format(&g_held); if (row == 2) stunts_format(); legend(in ? "STR_BACK" : NULL, NULL, NULL, NULL);
}
void ui_pause_open(void) {
    if (!g_pause_list) return;
    pause_rows(); g_pause_list->list_index = 0; g_stunt = g_stunt_top = 0;
    play(g_pause, "Intro", g_pause->root);
    pause_focus(0);
    header("STR_PAUSE");
    sfx_ui("Pause");
}
int ui_pause_frame(unsigned pressed, float dt) {
    if (!g_pause_list) return PAUSE_RESUME;
    int out = PAUSE_STAY;
    g_clock += dt;
    const int d = pressed & UI_DOWN ? 1 : pressed & UI_UP ? -1 : 0;
    if (g_pause_in) {
        if (g_pause_in == 3) options_input(&g_held, pressed, 1);
        else if (d) { if (g_stunt + d >= 0 && g_stunt + d < NSTUNTS) { g_stunt += d; stunts_format(); sfx_ui("UpDownDirectional"); } else sfx_ui("DirectionalFail"); }
        if (pressed & UI_BACK) { if (g_pause_in == 3) settings_save(); pause_focus(0); sfx_ui("Back"); }
    } else {
        if (d) { if (g_pause_list->list_index + d >= 0 && g_pause_list->list_index + d < g_npause) { g_pause_list->list_index += d; pause_focus(0); sfx_ui("UpDownDirectional"); } else sfx_ui("DirectionalFail"); }
        if (pressed & UI_ACCEPT) { const int i = g_pause_row[g_pause_list->list_index]; sfx_ui("Accept"); if (i == 2 || i == 3) pause_focus(i); else out = PAUSE_ROWS[i].out; }
        if (pressed & UI_BACK) { out = PAUSE_RESUME; sfx_ui("Back"); }
    }
    if (pressed & UI_START) { out = PAUSE_RESUME; settings_save(); sfx_ui("Back"); }
    tick(g_pause, dt);
    tick(g_header, dt);
    tick(g_legend, dt);
    overlay_begin();
    draw_layer(g_pause);
    draw_layer(g_header);
    if (g_pause_in) draw_layer(g_legend);
    flush();
    ui_overlay_done();
    return out;
}
