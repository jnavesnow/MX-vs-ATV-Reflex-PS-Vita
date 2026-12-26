/* ---- the Garage (GarageMenu.lyr) and its Rider page (GarageRiderCustomize.lyr, PurchasePopup.lyr), GarageHUB.lua and
 * GarageRiderCustomize.lua as OpenReflex's FrontEndGarage.cs has them ---- */
#define SHOP_MAX 128
static layer *g_garage, *g_wardrobe, *g_popup;
static gar_product g_line[SHOP_MAX], g_item[SHOP_MAX];
static int g_nline, g_nitem, g_line_i, g_item_i, g_line_top, g_item_top;
static int g_kind[8], g_nkinds, g_kind_i, g_shop_stage, g_hub_i; /* stage: 0 the kind, 1 the lines, 2 a line's items, 3 the popup */
static const char* g_kind_key[8];
/* the same shop sells the vehicle's parts (GarageVehicleCustomize.lyr, GarageVehicleCustomize.lua): a page of its own */
static layer *g_customize, *g_tuning, *g_poor; /* and VehicleTuningPopup.lyr, InsufficientFundsPopup.lyr */
static gar_part_type g_part_kind[32];
static int g_for_model;
static int in_parts(void) { return g_page == P_PARTS; }
static int shop_has(int id) { return in_parts() ? events_fitted(id) : events_worn(id); }
static void shop_put(int id) { if (in_parts()) events_fit(id); else events_wear(id); }
static int shop_goods(int type, int line, gar_product* out) { return in_parts() ? events_part_list(g_for_model, type, line, out, SHOP_MAX) : events_gear_list(type, line, out, SHOP_MAX); }

/* My Rides */
static layer* g_rides;
static gar_bike g_bikes[64];
static int g_nbikes_shown, g_bike_i, g_bike_top;
static int g_class_list[8], g_nclass_list, g_class_i, g_ride_stage; /* 0 the type, 1 its models, 2 the popup */
static const char* g_class_name[8];

/* the preview's camera: eye, look-at, and an offset in its own axes; it moves there in half a second */
static float g_cam[9], g_cam_from[9], g_cam_to[9], g_cam_t = 1;
static void camera_go(const float to[9], int now) {
    memcpy(g_cam_from, now ? to : g_cam, sizeof g_cam);
    memcpy(g_cam_to, to, sizeof g_cam);
    g_cam_t = now ? 1 : 0;
    if (now) memcpy(g_cam, to, sizeof g_cam);
}
static void camera_tick(float dt) {
    if (g_cam_t >= 1) return;
    g_cam_t = g_cam_t + dt / 0.5f < 1 ? g_cam_t + dt / 0.5f : 1;
    const float u = g_cam_t * g_cam_t * (3 - 2 * g_cam_t);
    for (int i = 0; i < 9; i++) g_cam[i] = g_cam_from[i] + (g_cam_to[i] - g_cam_from[i]) * u;
}
/* GarageRiderCustomize_Cameras.lua by gear type; type -1 the whole rider. GarageHUB_Cameras.lua for the hub (a bike) */
static const float* rider_camera(int type) {
    static const float all[9] = {-1.21f, 2.66f, 8.72f, -0.15f, 3.56f, 0.28f, -0.62f, -0.81f, -7.74f};
    static const float helmet[9] = {1.14f, 6.13f, 1.60f, 0.06f, 5.33f, 0.01f, -0.38f, -0.11f, -1.39f};
    static const float goggle[9] = {-1.43f, 6.14f, 1.65f, -0.07f, 5.46f, 0.24f, -0.36f, -0.24f, -1.26f};
    static const float jersey[9] = {-3.56f, 2.23f, 4.69f, 0.06f, 3.22f, 0.26f, -0.41f, -0.35f, -5.21f};
    static const float boots[9] = {-1.12f, 1.19f, 0.72f, 0.00f, 0.76f, -0.14f, -0.40f, -0.31f, -4.14f};
    static const float chest[9] = {1.02f, 4.52f, 2.44f, 0.20f, 4.28f, -0.09f, -0.07f, -0.08f, -1.90f};
    static const float neck[9] = {-1.23f, 5.63f, -2.71f, 0.02f, 4.82f, -0.22f, -0.39f, -0.19f, -1.07f};
    return type == 1 ? helmet : type == 2 ? goggle : type == 3 ? jersey : type == 4 ? boots : type == 9 ? chest : type == 11 ? neck : all;
}

static int focused_type(void) { return !g_nkinds ? -1 : in_parts() ? g_part_kind[g_kind_i].type : g_kind[g_kind_i]; }
static const gar_product* focused_product(void) {
    if (g_shop_stage == 1 && g_line_i < g_nline) return &g_line[g_line_i];
    if (g_shop_stage >= 2) {
        if (g_nitem && g_item_i < g_nitem) return &g_item[g_item_i];
        if (g_line_i < g_nline) return &g_line[g_line_i];
    }
    return NULL;
}
static const char* product_name(int product) {
    const char* k = events_title_key(product);
    return k ? k : "";
}

/* the profile's rider on its last bike; on the Rider page with the focused item tried on, on My Rides the focused bike */
static void garage_build(void) {
    if (g_page == P_RIDES) {
        if (!g_nbikes_shown) return;
        const gar_bike* b = &g_bikes[g_bike_i];
        int parts[64], gear[24], have_bike, have_rider;
        const int np = b->id >= 0 ? events_vehicle_parts(-1, b->id, parts, 64) : events_model_parts(b->model, parts, 64);
        models_build(b->model, parts, np, gear, events_rider_gear(-1, 0, gear, 24), &have_bike, &have_rider);
        g_garage_built = 0;
        return;
    }
    int parts[64], gear[24], bike, person, model;
    const int last = events_last_vehicle();
    model = events_vehicle_model(last);
    int np = events_vehicle_parts(-1, last, parts, 64);
    int ng = events_rider_gear(-1, 0, gear, 24);
    const gar_product* p = focused_product();
    if (p && p->children && g_nitem) p = &g_item[0];
    if (in_parts() && p && p->gear >= 0) { /* tried on */
        gar_item it;
        int i = 0;
        while (i < np && !(events_part(parts[i], &it) && it.type == focused_type())) i++;
        if (i < 64) parts[i] = p->gear;
        if (i == np && np < 64) np++;
    }
    if (g_page == P_RIDER && p && p->gear >= 0) {
        const int type = events_gear_type(p->gear);
        int i = 0;
        while (i < ng && events_gear_type(gear[i]) != type) i++;
        gear[i] = p->gear;
        if (i == ng) ng++;
    }
    static int was[91];
    int now[91] = {model, ng, np};
    memcpy(now + 3, gear, (size_t)ng * sizeof *gear);
    memcpy(now + 27, parts, (size_t)np * sizeof *parts);
    if (g_garage_built && !memcmp(was, now, sizeof now)) return;
    memcpy(was, now, sizeof was);
    models_build(model, parts, np, gear, ng, &bike, &person);
    g_garage_built = 1;
}

static int by_product_title(const void* a, const void* b) {
    const gar_product *x = a, *y = b;
    const int hx = x->product != 378 && x->product != 1722, hy = y->product != 378 && y->product != 1722; /* "No ..." first */
    if (hx != hy) return hx - hy;
    uint16_t s[TEXT_MAX], t[TEXT_MAX];
    localised(product_name(x->product), s, TEXT_MAX);
    localised(product_name(y->product), t, TEXT_MAX);
    int i = 0;
    while (s[i] && s[i] == t[i]) i++;
    return (int)s[i] - (int)t[i];
}
static void fill_items(void) {
    g_nitem = 0;
    if (g_line_i < g_nline && g_line[g_line_i].children)
        g_nitem = shop_goods(focused_type(), g_line[g_line_i].product, g_item);
    qsort(g_item, (size_t)g_nitem, sizeof *g_item, by_product_title);
    g_item_i = g_item_top = 0;
}
static void fill_lines(void) {
    g_nline = g_nkinds ? shop_goods(focused_type(), -1, g_line) : 0;
    qsort(g_line, (size_t)g_nline, sizeof *g_line, by_product_title);
    g_line_i = g_line_top = 0;
    fill_items();
}

static void number_text(node* in, const char* name, int value) {
    char raw[16], out[24];
    const int n = snprintf(raw, sizeof raw, "%d", value);
    int k = 0;
    for (int i = 0; i < n; i++) {
        out[k++] = raw[i];
        if ((n - 1 - i) % 3 == 0 && i < n - 1) out[k++] = ',';
    }
    out[k] = 0;
    char shadow[48];
    snprintf(shadow, sizeof shadow, "%sShadow", name);
    node* t = named(in, name);
    if (t) set_text(t, out);
    node* s = named(in, shadow);
    if (s) set_text(s, out);
}
static int line_worn(int line) {
    gar_product items[SHOP_MAX];
    const int n = shop_goods(focused_type(), line, items);
    for (int i = 0; i < n; i++)
        if (shop_has(items[i].gear)) return 1;
    return 0;
}
static void shop_list(node* container, const gar_product* data, int count, int cursor, int* top) {
    node* list = container ? named(container, "NavListContainer") : NULL;
    if (!list || !list->nkids) return;
    const int n = list->nkids;
    if (cursor < *top) *top = cursor;
    if (cursor >= *top + n) *top = cursor - n + 1;
    if (*top > count - n) *top = count - n;
    if (*top < 0) *top = 0;
    for (int s = 0; s < n; s++) {
        node* slot = list->kids[s];
        const int d = *top + s;
        slot->visible = d < count;
        if (d >= count) continue;
        item_text(slot, product_name(data[d].product));
        set_shown(slot, "NewImage", 0);
        set_shown(slot, "DLCImage", 0);
        set_shown(slot, "HasChildrenImage", data[d].children);
        set_shown(slot, "EquippedImage", data[d].children ? line_worn(data[d].product) : shop_has(data[d].gear));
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
static void parts_bars(void);
static void wardrobe_format(void) {
    node* r = in_parts() ? g_customize->root : g_wardrobe->root;
    node *kinds = named(r, in_parts() ? "PartTypeList" : "GearTypeList"), *lines = named(r, "PrimaryStoreList"), *items = named(r, "SecondaryStoreList");
    if (!kinds || !lines || !items) return;
    const int stage = g_shop_stage == 3 ? (g_nitem && g_line[g_line_i].children ? 2 : 1) : g_shop_stage;
    kinds->focused = stage == 0;
    lines->focused = lines->visible = stage == 1;
    items->focused = items->visible = stage == 2;
    node* title = named(r, "SelectedProductLineContainer"); /* the line's name over its items */
    if (title) title->visible = stage == 2;
    if (stage == 2 && title && g_line_i < g_nline) {
        node* t = named(title, "Text");
        if (t) set_text(t, product_name(g_line[g_line_i].product));
    }
    item_text(named(kinds, "Item0"), !g_nkinds ? "" : in_parts() ? g_part_kind[g_kind_i].key : g_kind_key[g_kind_i]);
    set_shown(kinds, "Item1", 0);
    set_shown(kinds, "LeftArrow", g_kind_i > 0);
    set_shown(kinds, "RightArrow", g_kind_i < g_nkinds - 1);
    shop_list(lines, g_line, g_nline, g_line_i, &g_line_top);
    shop_list(items, g_item, g_nitem, g_item_i, &g_item_top);
    number_text(r, "AccountBalance", events_balance());
    const gar_product* p = stage ? focused_product() : NULL;
    const int priced = p && !p->children && !p->owned;
    set_shown(r, "CostContainer", priced);
    if (priced) number_text(r, "ProductCost", p->price);
    node* brand = named(r, "BrandImageIcon");
    if (brand) {
        const int icon = p ? events_product_icon(p->product) : -1;
        if (icon >= 0) brand->mat = icon_material(icon);
        brand->visible = icon >= 0 && brand->mat.tex != 0;
    }
    if (in_parts()) parts_bars();
}

/* the popup: the product line and product names under the game's question */
static void popup_open(const gar_product* p) {
    uint16_t text[TEXT_MAX], part[TEXT_MAX];
    int n = localised("EMB_PURCHASE_POPUP_MESSAGE", text, TEXT_MAX), m = 0;
    while (m < n && text[m] != '\n') m++; /* its first line; the rest embeds the two names */
    const int line = p->parent;
    const int names[2] = {line >= 0 ? line : p->product, line >= 0 ? p->product : -1};
    for (int k = 0; k < 2; k++) {
        if (names[k] < 0) continue;
        const int len = localised(product_name(names[k]), part, TEXT_MAX);
        if (m + len + 2 >= TEXT_MAX) break;
        text[m++] = '\n';
        memcpy(text + m, part, (size_t)len * sizeof *part);
        m += len;
    }
    text[m] = 0;
    node* message = named(g_popup->root, "MessageText");
    if (message) {
        memcpy(message->text, text, (size_t)(m + 1) * sizeof *text);
        text_resize(message);
    }
    node* buttons = named(g_popup->root, "ButtonList");
    if (buttons) buttons->list_index = 0, buttons->focused = 1;
    play(g_popup, "PopupShow", g_popup->root);
    g_shop_stage = 3;
}

static void wardrobe_enter(void) {
    g_nkinds = events_gear_types(g_kind, g_kind_key, 8);
    g_kind_i = 0;
    g_shop_stage = 0;
    fill_lines();
    camera_go(rider_camera(-1), 1);
    g_scene_node = named(g_wardrobe->root, "RenderTarget");
    legend("STR_BACK", NULL, NULL, NULL);
    header("STR_GARAGE_RIDER");
    play(g_wardrobe, "LayerIn", g_wardrobe->root);
    set_shown(g_wardrobe->root, "LoadingSpinner", 0);
    wardrobe_format();
    g_garage_built = 0;
    g_load_in = 0.05f;
}

static void hub_focus(int i) {
    play(g_garage, i ? "VehicleUnfocused" : "VehicleFocused", g_garage->root);
    play(g_garage, i ? "RiderFocused" : "RiderUnfocused", g_garage->root);
    node* list = named(g_garage->root, "Garage List");
    if (list) list->list_index = i;
    g_hub_i = i;
}
static void garage_enter(void) {
    /* GarageHUB_Cameras.lua by the vehicle's type */
    static const struct { int type; float c[9]; } cameras[] = {
        {2, {-3.59f, 2.84f, 6.53f, 0.96f, 2.40f, -0.22f, -0.59f, 0.36f, -9.47f}},
        {11, {-4.97f, 2.82f, 9.87f, 1.36f, 2.40f, 0.74f, -0.37f, 0.84f, -7.08f}},
        {12, {-8.78f, 2.82f, 15.02f, 1.70f, 2.40f, -0.46f, -1.73f, 0.84f, -5.67f}},
        {14, {-5.82f, 2.82f, 16.67f, 3.99f, 2.40f, -0.20f, 0.93f, 0.84f, -2.38f}},
        {15, {-10.12f, 2.82f, 18.04f, 0.99f, 2.40f, -0.19f, -2.03f, 0.84f, -2.38f}}};
    const int type = events_model_type(events_vehicle_model(events_last_vehicle()));
    const float* at = cameras[0].c;
    for (unsigned i = 0; i < sizeof cameras / sizeof *cameras; i++) if (cameras[i].type == type) at = cameras[i].c;
    camera_go(at, 1);
    g_scene_node = named(g_garage->root, "RenderTarget");
    legend("STR_BACK", NULL, NULL, NULL);
    header("STR_GARAGE");
    play(g_garage, "LayerIn", g_garage->root);
    set_shown(g_garage->root, "LoadingSpinner", 0);
    hub_focus(g_hub_i);
    g_garage_built = 0;
    g_load_in = 0.05f;
}

static int g_garage_from; /* the page that opened it: the main menu, or Race And Ride */
static void garage_input(unsigned pressed) {
    const int side = pressed & UI_RIGHT ? 1 : pressed & UI_LEFT ? -1 : 0;
    if (side && g_hub_i + side >= 0 && g_hub_i + side <= 1) { hub_focus(g_hub_i + side); sfx_ui("LeftRightDirectional"); }
    else if (side) sfx_ui("DirectionalFail");
    if (pressed & UI_ACCEPT) {
        sfx_ui("Accept");
        leave(g_hub_i == 1 ? P_RIDER : P_RIDES);
    } else if (pressed & UI_BACK) { sfx_ui("Back"); leave(g_garage_from); } /* the career it belongs to is not on the Vita yet */
}

/* InsufficientFundsPopup.lua: any of its buttons closes it */
static int g_poor_open;
static void poor_open(void) {
    static const char* const say[3][2] = {{"TitleText", "STR_INSUFFICIENTFUNDS_TITLE"}, {"MessageText", "STR_INSUFFICIENTFUNDS_MESSAGE"}, {"ButtonText", "STR_CONTINUE"}};
    for (int i = 0; i < 3; i++) { node* t = named(g_poor->root, say[i][0]); if (t) set_text(t, say[i][1]); }
    glyph_for(named(g_poor->root, "ButtonImage"), "Xenon_Controller_Button_1"); sfx_ui("Accept"); play(g_poor, "PopupShow", g_poor->root); g_poor_open = 1; }

/* accept on a product: wear what is owned, else ask before paying for it */
static void take(const gar_product* p) {
    if (p->owned) {
        if (!shop_has(p->gear)) { shop_put(p->gear); sfx_ui("Accept"); }
    } else if (events_balance() >= p->price) { sfx_ui("Accept"); popup_open(p); }
    else poor_open();
}
static void shop_camera(int close);
static void wardrobe_input(unsigned pressed) {
    if (g_poor_open) { if (pressed & (UI_ACCEPT | UI_BACK)) { sfx_ui("Back"); g_poor_open = 0; } return; }
    const int side = pressed & UI_RIGHT ? 1 : pressed & UI_LEFT ? -1 : 0, up = pressed & UI_DOWN ? 1 : pressed & UI_UP ? -1 : 0;
    int changed = 0;
    if (g_shop_stage == 3) {
        node* buttons = named(g_popup->root, "ButtonList");
        if (buttons && side && buttons->list_index + side >= 0 && buttons->list_index + side <= 1) { buttons->list_index += side; sfx_ui("LeftRightDirectional"); }
        const gar_product* asked = g_nitem && g_line[g_line_i].children ? &g_item[g_item_i] : &g_line[g_line_i];
        const int yes = pressed & UI_ACCEPT && buttons && buttons->list_index == 0;
        if (pressed & (UI_ACCEPT | UI_BACK)) {
            const int back_to = asked == &g_item[g_item_i] && g_line[g_line_i].children ? 2 : 1;
            if (yes && events_buy(asked->asset, asked->price)) {
                shop_put(asked->gear);
                ((gar_product*)asked)->owned = 1;
                sfx_ui("Purchase");
            } else sfx_ui("Back");
            g_shop_stage = back_to;
            changed = 1;
        }
    } else if (g_shop_stage == 0) {
        if (side && g_kind_i + side >= 0 && g_kind_i + side < g_nkinds) { g_kind_i += side; fill_lines(); sfx_ui("LeftRightDirectional"); changed = 1; }
        else if (side) sfx_ui("DirectionalFail");
        if (pressed & UI_ACCEPT && g_nline) {
            g_shop_stage = 1;
            sfx_ui("Accept");
            shop_camera(1);
            changed = 1;
        } else if (pressed & UI_BACK) { sfx_ui("Back"); leave(in_parts() ? P_RIDES : P_GARAGE); }
    } else if (g_shop_stage == 1) {
        if (up && g_line_i + up >= 0 && g_line_i + up < g_nline) { g_line_i += up; fill_items(); sfx_ui("UpDownDirectional"); changed = 1; }
        if (pressed & UI_ACCEPT && g_nline) {
            if (g_line[g_line_i].children) { if (g_nitem) g_shop_stage = 2, sfx_ui("Accept"); }
            else take(&g_line[g_line_i]);
            changed = 1;
        } else if (pressed & UI_BACK) {
            g_shop_stage = 0;
            sfx_ui("Back");
            shop_camera(0);
            changed = 1;
        }
    } else {
        if (up && g_item_i + up >= 0 && g_item_i + up < g_nitem) { g_item_i += up; sfx_ui("UpDownDirectional"); changed = 1; }
        if (pressed & UI_ACCEPT && g_nitem) { take(&g_item[g_item_i]); changed = 1; }
        else if (pressed & UI_BACK) { g_shop_stage = 1; sfx_ui("Back"); changed = 1; }
    }
    if (changed) {
        wardrobe_format();
        g_load_in = 0.08f;
    }
}

static void garage_tick(float dt) {
    camera_tick(dt);
    if (g_shop_stage == 3 || g_ride_stage == 2) tick(g_popup, dt);
    if (g_ride_stage == 3) tick(g_tuning, dt);
    if (g_poor_open) tick(g_poor, dt);
    if (g_load_in >= 0 && (g_load_in -= dt) < 0) garage_build();
}

/* ---- My Rides (GarageMyRides.lyr, GarageMyRides.lua) ---- */
static int by_bike(const void* a, const void* b) { /* unlocked first, then by title */
    const gar_bike *x = a, *y = b;
    if (x->locked != y->locked) return x->locked - y->locked;
    uint16_t s[TEXT_MAX], t[TEXT_MAX];
    localised(x->key ? x->key : "", s, TEXT_MAX);
    localised(y->key ? y->key : "", t, TEXT_MAX);
    int i = 0;
    while (s[i] && s[i] == t[i]) i++;
    return (int)s[i] - (int)t[i];
}
static void fill_bikes(void) {
    g_nbikes_shown = g_nclass_list ? events_shop_bikes(g_class_list[g_class_i], g_bikes, 64) : 0;
    qsort(g_bikes, (size_t)g_nbikes_shown, sizeof *g_bikes, by_bike);
    g_bike_i = g_bike_top = 0;
    for (int i = 0; i < g_nbikes_shown; i++)
        if (g_bikes[i].equipped) g_bike_i = i;
}
/* GarageVehiclePresentation_Cameras.lua by vehicle type, raised 1.8: the vehicle stands on the floor */
static void ride_camera(int now) {
    static const struct { int type; float c[9]; } cameras[] = {
        {2, {-8.04f, -0.64f, -1.74f, -0.17f, 0.02f, -0.14f, -2.62f, 0.07f, -9.15f}},
        {3, {-8.04f, -0.64f, -1.74f, -0.17f, 0.02f, -0.14f, -2.62f, 0.07f, -9.15f}},
        {4, {-18.23f, -1.01f, -2.96f, 0.13f, 0.04f, -0.24f, -2.65f, 0.08f, 0.79f}},
        {11, {-19.30f, -0.52f, -3.48f, 0.06f, 1.08f, -0.52f, -4.54f, 0.12f, -6.12f}},
        {12, {-21.43f, -2.94f, -2.52f, 10.05f, -0.29f, 3.68f, -5.66f, 1.89f, -6.18f}},
        {14, {-18.66f, -1.35f, -3.34f, 5.42f, 0.85f, 1.77f, -5.81f, 0.28f, -7.69f}},
        {15, {-20.09f, -1.74f, -2.21f, 5.42f, 0.85f, 1.77f, -6.27f, 0.48f, -8.31f}}};
    const int type = g_nclass_list ? g_class_list[g_class_i] : 2;
    for (unsigned i = 0; i < sizeof cameras / sizeof *cameras; i++)
        if (cameras[i].type == type) {
            float c[9];
            memcpy(c, cameras[i].c, sizeof c);
            c[1] += 1.8f;
            c[4] += 1.8f;
            camera_go(c, now);
        }
}
static void rides_format(void) {
    node* r = g_rides->root;
    node *types = named(r, "VehicleTypeList"), *bikes = named(r, "VehicleList");
    if (!types || !bikes) return;
    types->focused = g_ride_stage == 0;
    bikes->focused = g_ride_stage > 0;
    item_text(named(types, "Item0"), g_nclass_list ? g_class_name[g_class_i] : "");
    set_shown(types, "Item1", 0);
    set_shown(types, "LeftArrow", g_class_i > 0);
    set_shown(types, "RightArrow", g_class_i < g_nclass_list - 1);
    node* list = named(bikes, "NavListContainer");
    if (list && list->nkids) {
        const int n = list->nkids, count = g_nbikes_shown;
        if (g_bike_i < g_bike_top) g_bike_top = g_bike_i;
        if (g_bike_i >= g_bike_top + n) g_bike_top = g_bike_i - n + 1;
        if (g_bike_top > count - n) g_bike_top = count - n;
        if (g_bike_top < 0) g_bike_top = 0;
        for (int i = 0; i < n; i++) {
            node* slot = list->kids[i];
            const int d = g_bike_top + i;
            slot->visible = d < count;
            if (d >= count) continue;
            item_text(slot, g_bikes[d].key ? g_bikes[d].key : "");
            set_shown(slot, "LockedImage", g_bikes[d].locked);
            set_shown(slot, "EquippedImage", g_bikes[d].equipped);
            set_shown(slot, "NewImage", 0);
            set_shown(slot, "DLCImage", 0);
        }
        list->list_index = g_bike_i - g_bike_top;
        node* bar = named(bikes, "Scrollbar");
        node* slider = bar ? named(bar, "Slider") : NULL;
        if (bar) bar->visible = count > n;
        if (slider && count > n) {
            const float h = bar->h, sh = h * n / count > 8 ? h * n / count : 8;
            slider->h = sh;
            slider->y = (h - sh) * g_bike_top / (count - n);
        }
    }
    number_text(r, "AccountBalance", events_balance());
    const gar_bike* b = g_nbikes_shown ? &g_bikes[g_bike_i] : NULL;
    const int priced = g_ride_stage > 0 && b && b->id < 0;
    set_shown(r, "CostContainer", priced);
    if (priced) number_text(r, "ProductCost", b->price);
    int stats[3][4] = {{0}};
    node* brand = named(r, "BrandImageIcon");
    if (brand) brand->visible = 0;
    if (b) {
        if (b->id >= 0) events_stats(-1, b->id, stats);
        else events_model_stats(b->model, stats);
        const int icon = events_brand_icon(b->model);
        if (brand && icon >= 0) {
            brand->mat = icon_material(icon);
            brand->visible = brand->mat.tex != 0;
        }
    }
    legend("STR_BACK", NULL, NULL, g_ride_stage > 0 && b && b->equipped ? "STR_GARAGE_VEHICLE_TUNE" : NULL);
    bars(named(r, "Engine_Attribute"), stats[0]);
    bars(named(r, "Suspension_Attribute"), stats[1]);
    bars(named(r, "Tires_Attribute"), stats[2]);
}
static int g_from_parts;
static void rides_enter(void) {
    g_nclass_list = events_bike_types(g_class_list, g_class_name, 8);
    const int back = g_from_parts; g_from_parts = 0;
    g_class_i = 0; /* the ridden one's */
    for (int i = 0; i < g_nclass_list; i++) if (g_class_list[i] == events_model_type(events_vehicle_model(events_last_vehicle()))) g_class_i = i;
    g_ride_stage = back; /* from its parts: on it again */
    fill_bikes();
    ride_camera(1);
    g_scene_node = named(g_rides->root, "RenderTarget");
    legend("STR_BACK", NULL, NULL, NULL);
    header("STR_MYRIDES");
    play(g_rides, "LayerIn", g_rides->root);
    set_shown(g_rides->root, "LoadingSpinner", 0);
    rides_format();
    g_load_in = 0.05f;
}
static int tuning_open(void);
static int tuning_input(unsigned pressed);
static void rides_input(unsigned pressed) {
    const int side = pressed & UI_RIGHT ? 1 : pressed & UI_LEFT ? -1 : 0, up = pressed & UI_DOWN ? 1 : pressed & UI_UP ? -1 : 0;
    int changed = 0;
    if (g_poor_open) { if (pressed & (UI_ACCEPT | UI_BACK)) { sfx_ui("Back"); g_poor_open = 0; } return; }
    if (g_ride_stage == 3) {
        if (tuning_input(pressed)) g_ride_stage = 1, changed = 1;
    } else if (g_ride_stage == 2) {
        node* buttons = named(g_popup->root, "ButtonList");
        if (buttons && side && buttons->list_index + side >= 0 && buttons->list_index + side <= 1) { buttons->list_index += side; sfx_ui("LeftRightDirectional"); }
        if (pressed & (UI_ACCEPT | UI_BACK)) {
            if (pressed & UI_ACCEPT && buttons && buttons->list_index == 0 && events_buy_bike(g_bikes[g_bike_i].model)) {
                const int model = g_bikes[g_bike_i].model;
                sfx_ui("Accept");
                fill_bikes();
                for (int i = 0; i < g_nbikes_shown; i++)
                    if (g_bikes[i].model == model) g_bike_i = i;
            } else sfx_ui("Back");
            g_ride_stage = 1;
            changed = 1;
        }
    } else if (g_ride_stage == 0) {
        if (side && g_class_i + side >= 0 && g_class_i + side < g_nclass_list) {
            g_class_i += side;
            fill_bikes();
            ride_camera(0);
            sfx_ui("LeftRightDirectional");
            changed = 1;
        } else if (side) sfx_ui("DirectionalFail");
        if (pressed & UI_ACCEPT && g_nbikes_shown) { g_ride_stage = 1; sfx_ui("Accept"); changed = 1; }
        else if (pressed & UI_BACK) { sfx_ui("Back"); leave(P_GARAGE); }
    } else {
        if (up && g_bike_i + up >= 0 && g_bike_i + up < g_nbikes_shown) { g_bike_i += up; sfx_ui("UpDownDirectional"); changed = 1; }
        if (pressed & UI_ACCEPT && g_nbikes_shown) {
            gar_bike* b = &g_bikes[g_bike_i];
            if (b->equipped) { sfx_ui("Accept"); leave(P_PARTS); }
            else if (b->locked) sfx_ui("Locked"); /* career wins open it */
            else if (b->id >= 0) {
                events_ride(b->id);
                for (int i = 0; i < g_nbikes_shown; i++) g_bikes[i].equipped = i == g_bike_i;
                sfx_ui("Accept");
                changed = 1;
            } else if (events_balance() >= b->price) {
                const gar_product p = {events_model_product(b->model), -1, -1, -1, 0, 0, b->price};
                sfx_ui("Accept");
                popup_open(&p);
                g_shop_stage = 0; /* the popup is this page's */
                g_ride_stage = 2;
                changed = 1;
            } else poor_open();
        } else if (pressed & UI_START && g_nbikes_shown && g_bikes[g_bike_i].equipped && tuning_open()) g_ride_stage = 3;
        else if (pressed & UI_BACK) { g_ride_stage = 0; sfx_ui("Back"); changed = 1; }
    }
    if (changed) {
        rides_format();
        g_load_in = 0.08f;
    }
}

#include "ui_parts.inc"
static void garage_load(void) {
    g_customize = layer_load("GarageVehicleCustomize.lyr");
    g_tuning = layer_load("VehicleTuningPopup.lyr");
    g_poor = layer_load("InsufficientFundsPopup.lyr");
    tuning_glyphs();
    g_rides = layer_load("GarageMyRides.lyr");
    g_garage = layer_load("GarageMenu.lyr");
    g_wardrobe = layer_load("GarageRiderCustomize.lyr");
    g_popup = layer_load("PurchasePopup.lyr");
    glyph_for(named(named(g_popup->root, "ButtonOne") ? named(g_popup->root, "ButtonOne") : g_popup->root, "ButtonImage"), "Xenon_Controller_Button_1");
    node* two = named(g_popup->root, "ButtonTwo");
    if (two) glyph_for(named(two, "ButtonImage"), "Xenon_Controller_Button_2");
}
