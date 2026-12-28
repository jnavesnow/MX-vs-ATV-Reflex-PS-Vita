/* ---- the practice lot (as the SHIELD viewer has it): the event on its boards, "Begin Event" ---- */
static font* g_lot_font; static material g_lot_poster; static struct { uint16_t text[64]; } g_lot_line[4]; static int g_lot_lines;
static void lot_line(const char* key, int number) {
    char n[16] = ""; if (number) snprintf(n, sizeof n, "%d ", number); uint16_t* t = g_lot_line[g_lot_lines++].text; int k = 0; for (; n[k]; k++) t[k] = (uint8_t)n[k]; localised(key, t + k, 64 - k);
}
void ui_lot_open(const choice_file* c) {
    g_extra_package = "InGame.ENG"; g_lot_font = font_named("ParalucentCondDemBol48"); g_extra_package = NULL; if (!g_lot_font) { say("lot: no font"); return; }
    if (c->poster[0][0]) g_lot_poster = named_material(c->poster[0], c->poster[1], c->poster[2]);
    const ev_choice* e = &c->ev; char type[64], upper[32]; int k = 0; do upper[k] = (char)toupper((unsigned char)e->activity[k]); while (e->activity[k++] && k < 31); upper[31] = 0; snprintf(type, sizeof type, "STR_MXACTIVITYTYPE_%s", upper);
    if (c->title[0]) lot_line(c->title, 0); lot_line(type, 0); lot_line(e->ai_skill == 0 ? "STR_AI_NONE" : e->ai_skill == 80 ? "STR_AI_LEVEL1" : e->ai_skill == 105 ? "STR_AI_LEVEL3" : e->ai_skill == 120 ? "STR_AI_LEVEL4" : "STR_AI_LEVEL2", 0);
    if (c->duration[0] && e->duration > 0) lot_line(c->duration, e->duration); say("lot board: %s, %s, picture %s%s", c->title, type, c->poster[2], g_lot_poster.tex ? "" : " (missing)");
}
static void lot_text(const uint16_t* text, float height, float x, float y, float room, const float c[4]) {
    static node n; memset(&n, 0, sizeof n); n.font = g_lot_font; n.text_height = height; n.resize = 1; int len = 0; while (text[len] && len < 63) n.text[len] = text[len], len++; n.text[len] = 0;
    const float w = width_of(g_lot_font, n.text, len) * n.text_height / g_lot_font->size; const xform m = {w > room ? room / w : 1, 0, 0, 1, x, y}; text_draw(&n, &m, c);
}
void ui_lot_board(const float m[16]) {
    if (!g_lot_font) return; overlay_begin(); gfx_plane(m); const xform one = {1, 0, 0, 1, 0, 0}; const float dim[4] = {0.8f, 0.8f, 0.8f, 1}, grey[4] = {0.87f, 0.87f, 0.87f, 1};
    if (g_lot_poster.tex) quad(&one, g_lot_poster.tex, 16, 12, 296, 364, g_lot_poster.u0, g_lot_poster.v0, g_lot_poster.u1, g_lot_poster.v1, dim);
    for (int i = 0; i < g_lot_lines; i++) lot_text(g_lot_line[i].text, 58, 316, 16 + 66 * i, 388, grey); flush(); gfx_plane(NULL); ui_overlay_done();
}
void ui_lot_wait(void) {
    if (!g_lot_font) return; static uint16_t t[64]; if (!t[0]) localised("STR_WAITING_FOR_PLAYERS", t, 64); int len = 0; while (t[len]) len++; const float x = 640 - width_of(g_lot_font, t, len) * 32 / g_lot_font->size / 2; const float black[4] = {0, 0, 0, 0.7f}, white[4] = {1, 1, 1, 1};
    overlay_begin(); lot_text(t, 32, x + 2, 662, 1280, black); lot_text(t, 32, x, 660, 1280, white); flush(); ui_overlay_done();
}
void ui_lot_draw(void) {
    if (!g_lot_font) return; static uint16_t t[64]; if (!t[0]) localised("STR_GAME_LOADING_DONE", t, 64); int len = 0; while (t[len]) len++; const float x = 640 - width_of(g_lot_font, t, len) * 48 / g_lot_font->size / 2; const float black[4] = {0, 0, 0, 0.7f}, white[4] = {1, 1, 1, 1};
    overlay_begin(); lot_text(t, 48, x + 2, 79, 1280, black); lot_text(t, 48, x, 77, 1280, white); flush(); ui_overlay_done();
}
/* a line in the game's own letters, over the race picture: 1280 x 720, from its upper left */
void ui_say(const char* text, float height, float x, float y, uint32_t abgr) {
    if (!g_lot_font) { g_extra_package = "InGame.ENG"; g_lot_font = font_named("ParalucentCondDemBol48"); g_extra_package = NULL; if (!g_lot_font) return; }
    uint16_t t[64]; int n = 0; for (; text[n] && n < 63; n++) t[n] = (uint8_t)text[n]; t[n] = 0; const float c[4] = {(abgr & 255) / 255.0f, (abgr >> 8 & 255) / 255.0f, (abgr >> 16 & 255) / 255.0f, (abgr >> 24) / 255.0f}; overlay_begin(); lot_text(t, height, x, y, 1280, c); flush(); ui_overlay_done();
}
