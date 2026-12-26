/* ---- Free Ride's challenges: the notice where one starts (SinglePlayer_AAA_Activation, AAANotification.lua), the page before (PreChallengePopup.lua) and after it (PostChallengePopup.lua) ---- */
static layer *g_area_layer, *g_challenge_page; static int g_challenge_after;
static const char* challenge_name(int kind) { return kind == 1 ? "HILLCLIMB" : kind == 6 ? "TRAILBLAZER" : "TARGETPRACTICE"; }
/* App.FormatDistance (whole feet), App.FormatTime, ChallengeFormatTargets */
static void challenge_value(int kind, float v, char* out, size_t n) {
    char unit[48];
    if (kind == 6) { if (v <= 0 || v > 3e38f) snprintf(out, n, "--:--.--"); else time_text(v, out, n); }
    else if (kind == 8) { key_text(v > 1 ? "STR_TARGETS_PLURAL" : "STR_TARGETS_SINGULAR", unit, sizeof unit); snprintf(out, n, "%d %s", (int)v, unit); }
    else { key_text("STR_UNIT_FEET", unit, sizeof unit); snprintf(out, n, "%d.0 %s", (int)v, unit); }
}
void ui_challenge_open(const ui_challenge* c, int after) {
    g_challenge_after = after; g_challenge_page = layer_load(after ? "PostChallengePopup.lyr" : "PreChallengePopup.lyr"); node *r = g_challenge_page->root, *t; char key[64], text[160], value[64];
    snprintf(key, sizeof key, "STR_%s_TITLE", challenge_name(c->kind)); if ((t = named(r, "TitleText"))) set_text(t, key);
    t = named(r, "MessageText");
    if (!after) {
        snprintf(key, sizeof key, "STR_%s_DESCRIPTION", challenge_name(c->kind)); if (t) t->resize = 0, set_text(t, key);
        static const char* const medal[3] = {"Bronze Medal Text", "Silver Medal Text", "Gold Medal Text"};
        for (int i = 0; i < 3; i++) { challenge_value(c->kind, c->criteria[i], value, sizeof value); say_in(named(r, medal[i]), value); }
        glyph_for(named(r, "ButtonImage"), "Xenon_Controller_Button_1");
        if ((t = named(r, "Record Text"))) {
            t->visible = c->has_record; challenge_value(c->kind, c->record, value, sizeof value); key_text("EMB_CHALLENGE_RECORD", text, sizeof text);
            char *a = strpbrk(text, "{<[%"), *b = a ? strpbrk(a + 1, "}>]%") : NULL; if (a) *a = 0; /* the string has the record's own string in it */
            char all[240]; snprintf(all, sizeof all, "%s%s%s%s", text, a || !text[0] || text[strlen(text) - 1] == ' ' ? "" : " ", value, b ? b + 1 : ""); say_in(t, all);
        }
    } else {
        static const char* const how[4] = {"STR_CHALLENGE_FAILURE", "STR_CHALLENGE_BRONZE", "STR_CHALLENGE_SILVER", "STR_CHALLENGE_GOLD"}; if (t) t->resize = 0, set_text(t, how[c->medal & 3]);
        if ((t = named(r, "CreditReward"))) t->visible = c->medal > 0;
        number_text(r, "PrizeCredits", c->prize); number_text(r, "BonusCredits", c->bonus); number_text(r, "TotalCredits", c->prize + c->bonus);
        node* list = named(r, "ButtonList"); static const char* const what[2][2] = {{"ButtonOne", "STR_POSTEVENT_RESTART"}, {"ButtonTwo", "STR_EXIT"}};
        for (int i = 0; i < 2; i++) { node* b = named(r, what[i][0]); if (b) glyph_for(named(b, "ButtonImage"), "Xenon_Controller_Button_1"); if (b && (t = named(b, "ButtonText"))) set_text(t, what[i][1]); }
        if (list) list->list_index = 0, list->focused = 1;
    }
    play(g_challenge_page, "PopupShow", r); sfx_ui("PopupShow");
}
int ui_challenge_frame(unsigned pressed, float dt) {
    int out = PAUSE_STAY; g_clock += dt;
    if (!g_challenge_after) { if (pressed & UI_ACCEPT) out = PAUSE_RESUME; }
    else {
        node* list = named(g_challenge_page->root, "ButtonList"); const int side = pressed & UI_RIGHT ? 1 : pressed & UI_LEFT ? -1 : 0;
        if (list && side && list->list_index + side >= 0 && list->list_index + side < 2) list->list_index += side, sfx_ui("LeftRightDirectional");
        if (pressed & UI_ACCEPT) out = list && list->list_index ? PAUSE_QUIT : PAUSE_RESTART;
    }
    if (out) sfx_ui("Accept");
    tick(g_challenge_page, dt); overlay_begin(); draw_layer(g_challenge_page); flush(); ui_overlay_done(); return out;
}
static void area_draw(int in, int needs) {
    static const struct { int id; const char* key; } CLASS[] = {{1, "ATV"}, {2, "MX"}, {3, "MXLITE"}, {10, "MX_VS_ATV"}, {11, "MX_VS_MXLITE"}, {12, "ATV_VS_MXLITE"}, {15, "MOTO"}, {16, "MACHINES"}, {17, "UNLIMITED"}, {19, "SUPERBUGGY"}, {21, "PROLITETRUCK"}, {22, "UTV"}, {24, "ATVFREESTYLE"}, {25, "MXFREESTYLE"}, {27, "PRO2TRUCK"}};
    if (!in && needs < 0) return;
    if (!g_area_layer) { g_extra_package = "InGame.ENG"; g_area_layer = layer_load("SinglePlayer_AAA_Activation"); g_extra_package = NULL; glyph_for(named(g_area_layer->root, "Button"), "Xenon_Controller_Button_7"); }
    node* r = g_area_layer->root; set_shown(r, "NotificationContainer", in); set_shown(r, "HelpContainer", needs >= 0);
    if (needs >= 0) for (unsigned i = 0; i < sizeof CLASS / sizeof *CLASS; i++) if (CLASS[i].id == needs) { char key[48]; snprintf(key, sizeof key, "STR_VEHICLECLASS_%s", CLASS[i].key); node* t = named(r, "Vehicle Text"); if (t) set_text(t, key); }
    overlay_begin(); draw_layer(g_area_layer); flush(); ui_overlay_done();
}
