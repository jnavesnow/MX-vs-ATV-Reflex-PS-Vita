/* ---- Options (OptionsFrontEnd.lua, and PauseOptions.lua while a race is held): the original's rows for what does something on the Vita, and in the same rows the port's own
 * switches. Not there: gamma, vibration, mouse, units and the controller page, which have nothing to act on here ---- */
#include "../app/settings.h"
typedef struct { const char* title; int* value; int n; const int* of; const char* const* say; } opt_row; /* title NULL ends a list; value NULL: a header */
static const int OPT_TENS[11] = {0, 10, 20, 30, 40, 50, 60, 70, 80, 90, 100}, OPT_BRIGHT[11] = {45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55}, OPT_ON[2] = {1, 0}, OPT_HIDE[2] = {0, 1}, OPT_FEW[7] = {0, 1, 2, 3, 4, 5, 6}, OPT_BACK[11] = {0, 2, 4, 6, 8, 10, 12, 14, 16, 18, 20}, OPT_VIEW[11] = {-10, -5, 0, 5, 10, 15, 20, 25, 30, 35, 40};
static const char *const SAY_PERCENT[11] = {"0%", "10%", "20%", "30%", "40%", "50%", "60%", "70%", "80%", "90%", "100%"}, *const SAY_ON[2] = {"STR_OPT_ON", "STR_OPT_OFF"},
    *const SAY_CAMERA[4] = {"STR_OPT_DC_1", "STR_OPT_DC_2", "STR_OPT_DC_3", "STR_OPT_DC_4"}, *const SAY_FEW[7] = {"0", "1", "2", "3", "4", "5", "6"}, *const SAY_SHARP[3] = {"STR_OPT_OFF", "High", "Highest"}, *const SAY_BACK[11] = {"Original", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10"}, *const SAY_VIEW[11] = {"-10", "-5", "Original", "+5", "+10", "+15", "+20", "+25", "+30", "+35", "+40"};
static const opt_row OPT_FRONT[] = {
    {"STR_OPT_DISPLAYSETTINGS"},
    {"STR_OPT_DRIVINGCAMERA", &g_set.camera, 4, OPT_FEW, SAY_CAMERA}, {"First Person FOV", &g_set.inside_view, 11, OPT_VIEW, SAY_VIEW}, {"First Person Back", &g_set.inside_back, 11, OPT_BACK, SAY_BACK}, {"Rigid Camera", &g_set.rigid, 2, OPT_ON, SAY_ON}, {"STR_OPT_BRIGHTNESS", &g_set.brightness, 11, OPT_BRIGHT, SAY_PERCENT}, {"STR_OPT_HUDVISIBILITY", &g_set.hud, 2, OPT_HIDE, SAY_ON},
    {"Vehicle Shadows", &g_set.bike_shadow, 2, OPT_ON, SAY_ON}, {"Dirt Spray", &g_set.dirt, 2, OPT_ON, SAY_ON}, {"Sharp Dirt", &g_set.dirt_detail, 3, OPT_FEW, SAY_SHARP}, {"Speed Line", &g_set.show_speed, 2, OPT_ON, SAY_ON},
    {"STR_OPT_AUDIOSETTINGS"},
    {"STR_OPT_EFFECTS", &g_set.sound.effects, 11, OPT_TENS, SAY_PERCENT}, {"STR_OPT_MUSIC", &g_set.sound.music, 11, OPT_TENS, SAY_PERCENT}, {"STR_OPT_ENGINE", &g_set.sound.engine, 11, OPT_TENS, SAY_PERCENT},
    {"Menu Sounds", &g_set.sound.menu, 11, OPT_TENS, SAY_PERCENT}, {"Crowd Sound", &g_set.sound.crowd, 2, OPT_ON, SAY_ON},
    {"STR_OPT_GAMESETTINGS"},
    {"Rivals On Track", &g_set.riders, 7, OPT_FEW, SAY_FEW}, {"Rival Contact", &g_set.rider_contact, 2, OPT_ON, SAY_ON}, {"Practice Lot", &g_set.lot, 2, OPT_ON, SAY_ON}, {"Preload In Menus", &g_set.preload, 2, OPT_ON, SAY_ON}, {"Unlock Everything", &g_set.everything, 2, OPT_ON, SAY_ON}, {"Memory Limit", &g_set.limit, 2, OPT_ON, SAY_ON},
    {NULL}};
static const opt_row OPT_PAUSE[] = {
    {"STR_OPT_DISPLAYSETTINGS"},
    {"STR_OPT_DRIVINGCAMERA", &g_set.camera, 4, OPT_FEW, SAY_CAMERA}, {"First Person FOV", &g_set.inside_view, 11, OPT_VIEW, SAY_VIEW}, {"First Person Back", &g_set.inside_back, 11, OPT_BACK, SAY_BACK}, {"Rigid Camera", &g_set.rigid, 2, OPT_ON, SAY_ON}, {"Sharp Dirt", &g_set.dirt_detail, 3, OPT_FEW, SAY_SHARP}, {"STR_OPT_HUDVISIBILITY", &g_set.hud, 2, OPT_HIDE, SAY_ON}, {"STR_OPT_BRIGHTNESS", &g_set.brightness, 11, OPT_BRIGHT, SAY_PERCENT},
    {"STR_OPT_AUDIOSETTINGS"},
    {"STR_OPT_EFFECTS", &g_set.sound.effects, 11, OPT_TENS, SAY_PERCENT}, {"STR_OPT_MUSIC", &g_set.sound.music, 11, OPT_TENS, SAY_PERCENT}, {"STR_OPT_ENGINE", &g_set.sound.engine, 11, OPT_TENS, SAY_PERCENT},
    {NULL}};
typedef struct { const opt_row* row[24]; node* list; int n; } opt_page;

static node* copied(const node* from, node* parent) {
    node* n = malloc(sizeof *n); *n = *from; n->parent = parent; n->kids = from->nkids ? malloc(from->nkids * sizeof *n->kids) : NULL;
    for (int i = 0; i < n->nkids; i++) n->kids[i] = copied(from->kids[i], n); return n;
}
/* the layout's first row and first header, as often as they are needed, one under the other as the original has them */
static void options_make(opt_page* p, node* at, const opt_row* rows, const char* backing) {
    node *headers = named(at, "NavListHeaders"), *list = named(at, "NavList"), *row = list ? named(list, "DrivingCameraContainer") : NULL, *head = headers ? named(headers, "DisplaySettingsContainer") : NULL, *back = named(at, backing);
    if (!row || !head) return; node** r = malloc(24 * sizeof *r); node** h = malloc(8 * sizeof *h); int nh = 0; float y = 4;
    for (; rows->title && p->n < 24; rows++) {
        node* n = copied(rows->value ? row : head, rows->value ? list : headers); n->x = 4; if (!rows->value && nh) y += 3; n->y = y; y += rows->value ? 27 : 28; node* t = named(n, "Title"); if (t) set_text(t, rows->title);
        if (rows->value) { r[p->n] = n; p->row[p->n++] = rows; } else { if (back && !nh && back->parent == headers) h[nh++] = back; h[nh++] = n; }
    }
    if (p->n > 17) { const float up = 27 * (p->n - 17); headers->y -= up; list->y -= up; } /* room for what is more than the page holds */
    if (back) back->h = y + 4; headers->kids = h; headers->nkids = nh; list->kids = r; list->nkids = p->n; list->list_index = 0; p->list = list;
}
static int option_at(const opt_row* r) { int k = 0; for (int i = 0; i < r->n; i++) if (r->of[0] > r->of[1] ? r->of[i] == *r->value : r->of[i] <= *r->value) k = i; return k; }
static void options_format(opt_page* p) {
    for (int i = 0; i < p->n; i++) { const int k = option_at(p->row[i]); node* t = named(p->list->kids[i], "Item0"); if (t) set_text(t, p->row[i]->say[k]); set_shown(p->list->kids[i], "LeftArrow", k > 0); set_shown(p->list->kids[i], "RightArrow", k < p->row[i]->n - 1); }
}
static void vehicle_forget(void);
static void options_apply(const opt_row* r) {
    if (r->value >= &g_set.sound.on && r->value <= &g_set.sound.menu) sound_volumes(&g_set.sound);
    if (r->value == &g_set.everything) events_unlock(g_set.everything), vehicle_forget();
}
static void options_input(opt_page* p, unsigned pressed, int wrap) {
    const int d = pressed & UI_DOWN ? 1 : pressed & UI_UP ? -1 : 0, side = pressed & UI_RIGHT ? 1 : pressed & UI_LEFT ? -1 : 0; if (!p->list || !p->n) return;
    if (d) { int i = p->list->list_index + d; if (wrap) i = (i + p->n) % p->n; if (i >= 0 && i < p->n) { p->list->list_index = i; sfx_ui("UpDownDirectional"); } else sfx_ui("DirectionalFail"); }
    if (side) { const opt_row* r = p->row[p->list->list_index]; const int k = option_at(r) + side; if (k < 0 || k >= r->n) { sfx_ui("DirectionalFail"); return; } const int music = g_set.sound.music; *r->value = r->of[k]; options_apply(r); if (!wrap && !music && g_set.sound.music) sfx_menu_music(1); sfx_ui("LeftRightDirectional"); options_format(p); }
}
static layer* g_options; static opt_page g_front;
static void options_load(void) { g_options = layer_load("OptionsFrontEnd.lyr"); options_make(&g_front, g_options->root, OPT_FRONT, "LeftListBacking"); }
static void options_enter(void) { legend("STR_BACK", NULL, NULL, NULL); header("STR_OPTIONS"); play(g_options, "LayerIn", g_options->root); options_format(&g_front); }
static void leave(int page);
static void options_page_input(unsigned pressed) { if (pressed & UI_BACK) { sfx_ui("Back"); settings_save(); leave(P_MENU); } else options_input(&g_front, pressed, 0); }
