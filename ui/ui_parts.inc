/* ---- a vehicle's parts (GarageVehicleCustomize.lua; the shop itself is ui_garage.inc's) and its tuning (GarageVehicleTuning.lua, VehicleTuningPopup.lyr) ---- */
/* GarageVehicleCustomize_Cameras.lua by vehicle type and part, raised as My Rides' own */
static void shop_camera(int close) {
    static const struct { int atv; const char* part; float c[9]; } at[] = {
        {0, "GraphicKit", {-6.43f, 3.16f, 1.76f, -0.17f, 0.35f, -0.41f, -1.76f, -0.25f, -6.19f}},
        {0, "HandGuards", {-2.67f, 3.46f, 2.49f, 0.13f, 1.67f, 0.65f, -0.66f, 0, -2.06f}},
        {0, "Handlebar", {-2.67f, 3.46f, 2.49f, 0.13f, 1.67f, 0.65f, -0.66f, 0, -2.06f}},
        {0, "Exhaust", {5.62f, 2.66f, -1.56f, 0.20f, 0.44f, -0.59f, -1.13f, 0, -5.19f}},
        {0, "Tires", {-2.89f, 0.59f, -5.55f, 0.01f, -0.84f, -0.17f, -0.99f, 0.88f, -6.10f}},
        {0, "Forks", {3.19f, 2.44f, 3.08f, -0.01f, 0.43f, 1.63f, -0.97f, 0.19f, -5.45f}},
        {0, "Wheels", {3.82f, -0.37f, 9.79f, 0, 0, 0, -0.47f, 0.03f, -2.25f}},
        {1, "GraphicKit", {-5.99f, 5.78f, 4.74f, -0.05f, 0.35f, -0.48f, -1.42f, -0.08f, -4.90f}},
        {1, "HandGuards", {-2.26f, 3.35f, 2.22f, -0.06f, 1.66f, 0.55f, -0.51f, -0.28f, -3.29f}},
        {1, "Handlebar", {-2.26f, 3.35f, 2.22f, -0.06f, 1.66f, 0.55f, -0.51f, -0.28f, -3.29f}},
        {1, "Exhaust", {3.10f, 0.39f, -4.71f, 0.65f, 0.05f, -2.39f, -0.60f, -0.07f, -1.87f}},
        {1, "Tires", {-2.42f, -0.07f, -8.25f, -0.10f, -0.94f, -0.28f, -1.69f, -0.03f, -5.06f}},
        {1, "Aarms", {2.48f, 1.14f, 9.06f, 0, -0.33f, 1.85f, -1.03f, -0.47f, -0.11f}},
        {1, "Bumper", {-2.00f, 1.01f, 4.11f, -0.01f, 0, 2.28f, -0.65f, 0.02f, -2.65f}},
        {1, "NerfBars", {-3.70f, 1.73f, -2.26f, -0.76f, -1.04f, -0.19f, -0.66f, 0, -3.24f}},
        {1, "ShockSprings", {-3.75f, 2.36f, 6.04f, 0.03f, -0.62f, -0.38f, -1.51f, -0.50f, -2.93f}},
        {1, "Wheels", {-4.69f, -0.13f, 2.37f, 0.09f, -0.59f, 0.20f, -0.99f, -0.08f, -8.50f}},
        {1, "FrameMaterial", {-10.25f, 0.12f, -1.19f, 0.04f, -0.22f, -0.15f, -1.78f, -0.15f, -1.92f}},
        {1, "SwingarmMaterial", {-3.75f, 2.62f, -12.11f, 0.01f, -0.96f, -1.56f, -1.36f, 0.49f, 0.04f}}};
    static const float mxlite_exhaust[9] = {5.62f, 2.66f, -1.56f, 0.37f, 0.44f, -1.70f, -1.13f, 0, -5.19f};
    if (!in_parts()) { camera_go(rider_camera(close ? focused_type() : -1), 0); return; }
    if (!close) { ride_camera(0); return; }
    const int type = events_model_type(g_for_model);
    const char* part = g_part_kind[g_kind_i].factory;
    float c[9] = {15, 5, 1, 0, 0, 0, 0, 0, 0}; /* the script's own when it knows none */
    for (unsigned i = 0; i < sizeof at / sizeof *at; i++) if (at[i].atv == (type == 4) && !strcmp(at[i].part, part)) memcpy(c, at[i].c, sizeof c);
    if (type == 2 && !strcmp(part, "Exhaust")) memcpy(c, mxlite_exhaust, sizeof c);
    c[1] += 1.8f;
    c[4] += 1.8f;
    camera_go(c, 0);
}
/* only the bars the part in question changes */
static void parts_bars(void) {
    static const char* const name[3] = {"Engine_Attribute", "Suspension_Attribute", "Tires_Attribute"};
    const int tuned = g_nkinds ? g_part_kind[g_kind_i].tuning : -1;
    const gar_product* p = g_nline ? &g_line[g_line_i] : NULL;
    if (p && p->children) p = g_nitem ? &g_item[g_item_i] : NULL;
    int v[3][4];
    events_model_stats(g_for_model, v);
    for (int a = 0; a < 3; a++) {
        node* n = named(g_customize->root, name[a]);
        if (!n) continue;
        n->visible = tuned == 2 * a;
        if (p && tuned == 2 * a) v[a][2] = events_part_tune(p->gear, 0), v[a][3] = events_part_tune(p->gear, 1);
        bars(n, v[a]);
    }
}
static void parts_enter(void) {
    g_for_model = events_vehicle_model(events_last_vehicle());
    g_nkinds = events_part_types(g_for_model, g_part_kind, 32);
    g_kind_i = 0;
    g_shop_stage = g_nkinds == 1; /* a buggy or truck has its paint only */
    g_from_parts = 1;
    fill_lines();
    ride_camera(1);
    if (g_shop_stage) shop_camera(1);
    g_scene_node = named(g_customize->root, "RenderTarget");
    legend("STR_BACK", NULL, NULL, NULL);
    header("STR_GARAGE_VEHICLE_CUSTOMIZE");
    play(g_customize, "LayerIn", g_customize->root);
    set_shown(g_customize->root, "LoadingSpinner", 0);
    wardrobe_format();
    g_garage_built = 0;
    g_load_in = 0.05f;
}

static int g_tune_row, g_tune[8], g_tune_base[3][4], g_tuned;
static const char* const TUNE_LISTS[2] = {"BrakingList", "SteeringList"};
static void tuning_glyphs(void) {
    glyph_for(named(g_tuning->root, "BackImage"), "Xenon_Controller_Button_2");
    glyph_for(named(g_tuning->root, "AcceptImage"), "Xenon_Controller_Button_1");
}
static void tuning_format(void) {
    static const char* const name[3] = {"Engine_Attribute", "Suspension_Attribute", "Tires_Attribute"}, *const about[5] = {"ENGINE", "SUSPENSION", "TIRES", "BRAKING", "STEERING"};
    node* r = g_tuning->root;
    node* list = named(r, "TuningList");
    if (list) list->list_index = g_tune_row, list->focused = 1;
    for (int a = 0; a < 3; a++) {
        const int v[4] = {g_tune_base[a][0], g_tune_base[a][1], g_tune[2 * a], g_tune[2 * a + 1]};
        node* n = named(r, name[a]);
        if (!n) { char other[32]; snprintf(other, sizeof other, "%s", name[a]); other[0] += 32; n = named(r, other); }
        bars(n, v);
    }
    for (int k = 0; k < 2; k++) {
        node* n = named(r, TUNE_LISTS[k]);
        const int i = g_tune[6 + k] * 2 / 100;
        if (n) n->list_index = i < 0 ? 0 : i > 2 ? 2 : i;
    }
    char key[48];
    snprintf(key, sizeof key, "STR_TUNE_%s_DESCRIPTION", about[g_tune_row]);
    node* text = named(r, "DescriptionText");
    if (text) set_text(text, key);
}
static int tuning_open(void) {
    if (!events_tuning(g_tune)) return 0;
    events_stats(-1, events_last_vehicle(), g_tune_base);
    g_tune_row = g_tuned = 0;
    sfx_ui("Accept");
    play(g_tuning, "PopupShow", g_tuning->root);
    tuning_format();
    return 1;
}
/* 1: closed; accept and back both keep the changes */
static int tuning_input(unsigned pressed) {
    const int up = pressed & UI_DOWN ? 1 : pressed & UI_UP ? -1 : 0, side = pressed & UI_RIGHT ? 1 : pressed & UI_LEFT ? -1 : 0;
    if (up && g_tune_row + up >= 0 && g_tune_row + up < 5) { g_tune_row += up; sfx_ui("UpDownDirectional"); }
    if (side && g_tune_row < 3) { /* 5 of 100 from one of its two to the other */
        int* v = &g_tune[2 * g_tune_row];
        const int* base = g_tune_base[g_tune_row];
        if (side < 0 ? v[0] - 5 >= 0 && v[1] + 5 + base[1] <= 100 : v[0] + 5 + base[0] <= 100 && v[1] - 5 >= 0) {
            v[0] += 5 * side;
            v[1] -= 5 * side;
            g_tuned = 1;
            sfx_ui("LeftRightDirectional");
        }
    } else if (side) {
        int* v = &g_tune[3 + g_tune_row];
        const int i = *v * 2 / 100 + side;
        if (i >= 0 && i <= 2) { *v = i * 50; g_tuned = 1; sfx_ui("LeftRightDirectional"); }
    }
    if (up || side) tuning_format();
    if (!(pressed & (UI_ACCEPT | UI_BACK))) return 0;
    sfx_ui(pressed & UI_ACCEPT ? "Accept" : "Back");
    if (g_tuned) events_tune(g_tune);
    return 1;
}
