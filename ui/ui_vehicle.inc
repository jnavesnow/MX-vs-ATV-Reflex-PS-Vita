/* ---- Vehicle Select (VehicleSelect.lyr, VehicleSelect.lua as OpenReflex's FrontEndVehicleSelect.cs has it): rider, then
 * vehicle type, then vehicle; the chosen two stand behind the lists ---- */
#define GAR_RIDERS 96
#define GAR_VEHICLES 96
static layer* g_vehicle;
static gar_rider g_riders[GAR_RIDERS];
static gar_type g_vtypes[16];
static gar_vehicle g_vehicles[GAR_VEHICLES];
static int g_nriders, g_nvtypes, g_nvehicles, g_rider_i, g_vtype_i, g_veh_i, g_stage, g_vtype_top, g_veh_top, g_gar_event = -1;
static node* g_target;            /* the layout's "RenderTarget" image: the 3D picture goes where it is drawn */
static float g_load_in = -1;      /* seconds until the models are built again */
static int g_garage_built;        /* the garage's models stand; 0: another page built over them */
static float g_rider_slide, g_rider_from;
static int g_rider_old = -1;

static int chosen_vehicle_type(void) { return g_nvtypes ? g_vtypes[g_vtype_i].id : -1; }

/* VehicleSelect_Cameras.lua (types 2..4): eye, look-at, offset in the camera's axes */
static const float SELECT_CAMERA[9] = {-10.33f, 3.00f, 9.82f, 0.96f, 2.40f, -0.22f, -3.21f, -0.12f, -4.80f};
static void preview_draw_camera(const float c[9], int place) {
    const float *cam = c, *part = c + 3, *post = c + 6;
    float f[3], r[3], u[3], p[3], len;
    for (int i = 0; i < 3; i++) f[i] = part[i] - cam[i];
    len = sqrtf(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    for (int i = 0; i < 3; i++) f[i] /= len;
    r[0] = f[2]; r[1] = 0; r[2] = -f[0]; /* up x forward */
    len = sqrtf(r[0] * r[0] + r[2] * r[2]);
    r[0] /= len; r[2] /= len;
    u[0] = f[1] * r[2] - f[2] * r[1]; u[1] = f[2] * r[0] - f[0] * r[2]; u[2] = f[0] * r[1] - f[1] * r[0];
    for (int i = 0; i < 3; i++) p[i] = cam[i] + r[i] * post[0] + u[i] * post[1] + f[i] * post[2];
    const float k = 1.0f / tanf(34.0f * 3.14159265f / 360), aspect = (float)g_width / (float)g_height, n = 0.3f, far = 400;
    const float a = (far + n) / (far - n), b = -2 * far * n / (far - n);
    const float tr = -(r[0] * p[0] + r[1] * p[1] + r[2] * p[2]), tu = -(u[0] * p[0] + u[1] * p[1] + u[2] * p[2]), tf = -(f[0] * p[0] + f[1] * p[1] + f[2] * p[2]);
    float m[16];
    for (int i = 0; i < 4; i++) {
        const float x = i < 3 ? r[i] : tr, y = i < 3 ? u[i] : tu, w = i < 3 ? f[i] : tf;
        m[i * 4] = x * k / aspect;
        m[i * 4 + 1] = y * k;
        m[i * 4 + 2] = w * a + (i == 3 ? b : 0);
        m[i * 4 + 3] = w;
    }
    const float from[3] = {-f[0], -f[1] + 0.35f, -f[2]};
    models_preview(m, place, from);
    overlay_begin();
}
static void preview_draw(void);

static void preview_build(void) {
    if (!g_nvehicles) return;
    const gar_rider* rider = &g_riders[g_rider_i];
    const gar_vehicle* v = &g_vehicles[g_veh_i];
    int parts[32], gear[24], bike, person;
    const int np = events_vehicle_parts(rider->id, v->id, parts, 32), ng = events_rider_gear(rider->id, rider->gear_set, gear, 24);
    models_build(v->model, parts, np, gear, ng, &bike, &person);
}

static void item_text(node* item, const char* k) {
    node* t = item ? named(item, "Text") : NULL;
    if (t) set_text(t, k);
    node* shadow = item ? named(item, "TextShadow") : NULL;
    if (shadow) set_text(shadow, k);
}
/* a list of five slots: the first shown entry follows the cursor */
static void list_format(node* container, int count, int cursor, int* top, const char* (*text)(int), int (*dim)(int)) {
    node* list = named(container, "NavListContainer");
    if (!list) return;
    const int n = list->nkids;
    if (cursor < *top) *top = cursor;
    if (cursor >= *top + n) *top = cursor - n + 1;
    if (*top > count - n) *top = count - n;
    if (*top < 0) *top = 0;
    for (int s = 0; s < n; s++) {
        const int d = *top + s;
        list->kids[s]->visible = d < count;
        if (d >= count) continue;
        item_text(list->kids[s], text(d));
        node* t = named(list->kids[s], "Text");
        if (t) t->ac[0] = t->ac[1] = t->ac[2] = dim(d) ? 0.45f : 1;
    }
    list->list_index = cursor - *top;
    node* bar = named(container, "Scrollbar");
    node* slider = bar ? named(bar, "Slider") : NULL;
    if (bar) bar->visible = count > n;
    if (slider && count > n) {
        const float h = bar->h, sh = h * n / count > 8 ? h * n / count : 8;
        slider->h = sh;
        slider->y = (h - sh) * *top / (count - n);
    }
}
static const char* vtype_text(int i) { return g_vtypes[i].key ? g_vtypes[i].key : ""; }
static int vtype_dim(int i) { return g_vtypes[i].locked; }
static const char* vehicle_text(int i) { return g_vehicles[i].key ? g_vehicles[i].key : ""; }
static int vehicle_dim(int i) { (void)i; return g_nvtypes && g_vtypes[g_vtype_i].locked; }
static const char* rider_text(int i) { return i < 0 || i >= g_nriders ? "" : g_riders[i].id < 0 ? "STR_MYRIDES" : g_riders[i].name; }

static void bars(node* container, const int v[4]) {
    for (int k = 0; container && k < 2; k++) {
        node* a = named(container, k ? "Attribute2" : "Attribute1");
        node *back = a ? named(a, "Background") : NULL, *base = a ? named(a, "Base") : NULL, *bonus = a ? named(a, "Bonus") : NULL;
        const float max = back ? back->w : 160, step = max / 20;
        const float w0 = floorf(v[k] / 100.0f * max / step) * step, w1 = floorf(v[2 + k] / 100.0f * max / step) * step;
        if (base) { base->x = 0; base->w = w0; base->visible = w0 > 0; }
        if (bonus) { bonus->x = w0; bonus->w = w1; bonus->visible = w1 > 0; }
    }
}

static void vehicle_format(void) {
    node* r = g_vehicle->root;
    node *riders = named(r, "RiderList"), *types = named(r, "VehicleTypeList"), *vehicles = named(r, "VehicleList"), *chosen = named(r, "SelectedVehicleTypeContainer");
    if (!riders || !types || !vehicles) return;
    riders->focused = g_stage == 0;
    types->focused = types->visible = g_stage == 1;
    vehicles->focused = vehicles->visible = g_stage == 2;
    if (chosen) {
        chosen->visible = g_stage == 2;
        node* t = named(chosen, "Text");
        if (t && g_nvtypes) set_text(t, vtype_text(g_vtype_i));
    }
    item_text(named(riders, "Item0"), rider_text(g_rider_i));
    node* other = named(riders, "Item1");
    if (other) {
        other->visible = g_rider_slide < 1 && g_rider_old >= 0;
        if (other->visible) item_text(other, rider_text(g_rider_old));
    }
    set_shown(riders, "LeftArrow", g_rider_i > 0);
    set_shown(riders, "RightArrow", g_rider_i < g_nriders - 1);
    list_format(types, g_nvtypes, g_vtype_i, &g_vtype_top, vtype_text, vtype_dim);
    list_format(vehicles, g_nvehicles, g_veh_i, &g_veh_top, vehicle_text, vehicle_dim);
    int stats[3][4] = {{0}};
    node* brand = named(r, "BrandImageIcon");
    if (brand) brand->visible = 0;
    if (g_nvehicles) {
        const gar_vehicle* v = &g_vehicles[g_veh_i];
        events_stats(g_riders[g_rider_i].id, v->id, stats);
        const int icon = events_brand_icon(v->model);
        if (brand && icon >= 0) {
            brand->mat = icon_material(icon);
            brand->visible = brand->mat.tex != 0;
        }
    }
    bars(named(r, "Engine_Attribute"), stats[0]);
    bars(named(r, "Suspension_Attribute"), stats[1]);
    bars(named(r, "Tires_Attribute"), stats[2]);
}

/* VehicleSelect_VehicleListSort: by the store product's title */
static int by_title(const void* a, const void* b) {
    uint16_t x[TEXT_MAX], y[TEXT_MAX];
    localised(((const gar_vehicle*)a)->key ? ((const gar_vehicle*)a)->key : "", x, TEXT_MAX);
    localised(((const gar_vehicle*)b)->key ? ((const gar_vehicle*)b)->key : "", y, TEXT_MAX);
    int i = 0;
    while (x[i] && x[i] == y[i]) i++;
    return (int)x[i] - (int)y[i];
}
static void fill_vehicles(void) {
    g_nvehicles = g_nvtypes ? events_vehicles(g_riders[g_rider_i].id, g_vtypes[g_vtype_i].id, g_vehicles, GAR_VEHICLES) : 0;
    qsort(g_vehicles, (size_t)g_nvehicles, sizeof *g_vehicles, by_title);
    g_veh_i = g_veh_top = 0;
    /* the player's last equipped bike first */
    if (g_nriders && g_riders[g_rider_i].id < 0)
        for (int i = 0; i < g_nvehicles; i++)
            if (g_vehicles[i].id == events_last_vehicle()) g_veh_i = i;
    g_load_in = 0.08f;
}
static void fill_types(void) {
    g_nvtypes = g_nriders ? events_rider_types(chosen_type()->type_id, g_riders[g_rider_i].id, g_vtypes, 16) : 0;
    g_vtype_i = g_vtype_top = 0;
    fill_vehicles();
}

static void vehicle_forget(void) { g_gar_event = -1; } /* the lists are made anew: what is owned has changed */
static void vehicle_enter(void) {
    const int type = chosen_type()->type_id;
    g_scene_node = g_target;
    if (g_gar_event != type) {
        g_gar_event = type;
        g_nriders = events_riders(type, g_riders, GAR_RIDERS);
        g_rider_i = 0;
        fill_types();
        g_stage = 0;
    }
    g_rider_slide = 1;
    g_load_in = 0.05f;
    legend("STR_BACK", NULL, NULL, NULL);
    header("STR_VEHICLE_SELECT");
    play(g_vehicle, "LayerIn", g_vehicle->root);
    set_shown(g_vehicle->root, "LoadingSpinner", 0);
    vehicle_format();
}

static void vehicle_load(void) {
    g_vehicle = layer_load("VehicleSelect.lyr");
    g_target = named(g_vehicle->root, "RenderTarget");
}

static void leave(int page);
static int guest_vehicle_fits(void); static void choice_vehicle(void); void net_leave(void); void net_ready(int on);
static void vehicle_input(unsigned pressed) {
    const int side = pressed & UI_RIGHT ? 1 : pressed & UI_LEFT ? -1 : 0, up = pressed & UI_DOWN ? 1 : pressed & UI_UP ? -1 : 0;
    int changed = 0;
    if (g_stage == 0) {
        if (side && g_rider_i + side >= 0 && g_rider_i + side < g_nriders) {
            g_rider_old = g_rider_i;
            g_rider_i += side;
            g_rider_from = side * 284.0f;
            g_rider_slide = 0;
            node* other = named(g_vehicle->root, "Item1");
            if (other) other->x = 3 - g_rider_from;
            fill_types();
            sfx_ui("LeftRightDirectional");
            changed = 1;
        } else if (side) sfx_ui("DirectionalFail");
        if (pressed & UI_ACCEPT && g_nvtypes) { g_stage = 1; sfx_ui("Accept"); changed = 1; }
        else if (pressed & UI_BACK) { sfx_ui("Back"); if (g_net_mode) { net_leave(); leave(P_SESSIONS); } else leave(P_EVENTS); }
    } else if (g_stage == 1) {
        if (up && g_vtype_i + up >= 0 && g_vtype_i + up < g_nvtypes) { g_vtype_i += up; fill_vehicles(); sfx_ui("UpDownDirectional"); changed = 1; }
        if (pressed & UI_ACCEPT) {
            if (g_vtypes[g_vtype_i].locked || !g_nvehicles) sfx_ui("DirectionalFail"); /* a vehicle that cannot be drawn yet */
            else { g_stage = 2; sfx_ui("Accept"); changed = 1; }
        } else if (pressed & UI_BACK) { g_stage = 0; g_vtype_i = 0; fill_vehicles(); sfx_ui("Back"); changed = 1; }
    } else {
        if (up && g_veh_i + up >= 0 && g_veh_i + up < g_nvehicles) { g_veh_i += up; g_load_in = 0.08f; sfx_ui("UpDownDirectional"); changed = 1; }
        if (pressed & UI_ACCEPT && g_nvehicles && g_net_mode) { if (guest_vehicle_fits()) { sfx_ui("Accept"); choice_vehicle(); net_ready(1); leave(P_LOBBY); } else sfx_ui("DirectionalFail"); }
        else if (pressed & UI_ACCEPT && g_nvehicles) { sfx_ui("Accept"); leave(P_LOCATIONS); }
        else if (pressed & UI_BACK) { g_stage = 1; sfx_ui("Back"); changed = 1; }
    }
    if (changed) vehicle_format();
}

static void vehicle_tick(float dt) {
    if (g_rider_slide < 1) {
        g_rider_slide = g_rider_slide + dt / 0.15f < 1 ? g_rider_slide + dt / 0.15f : 1;
        const float u = 1 - g_rider_slide;
        node* list = named(g_vehicle->root, "RiderList");
        list = list ? named(list, "NavListContainer") : NULL;
        if (list) list->ax = g_rider_from * u * u * u * u * u;
        if (g_rider_slide >= 1) vehicle_format();
    }
    /* built a moment after the cursor rests, so a held direction does not load every entry it passes */
    if (g_load_in >= 0 && (g_load_in -= dt) < 0) preview_build();
}
