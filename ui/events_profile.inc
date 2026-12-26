/* ---- the player's profile and the garage's shop (GarageRiderCustomize.lua as OpenReflex's FrontEndGarage.cs has it) ---- */

static int owned(int asset) {
    for (int i = 0; i < g_profile.nowned; i++)
        if (g_profile.owned[i] == asset) return 1;
    return 0;
}
static void own(int asset) {
    if (asset >= 0 && !owned(asset) && g_profile.nowned < (int)(sizeof g_profile.owned / sizeof *g_profile.owned)) g_profile.owned[g_profile.nowned++] = asset;
}
static const char* const TUNE_COLUMNS[8] = {"Engine1", "Engine2", "Suspension1", "Suspension2", "Tire1", "Tire2", "Braking", "Steering"};

static void unlock(int product) {
    for (int i = 0; i < g_profile.nunlocked; i++)
        if (g_profile.unlocked[i] == product) return;
    if (g_profile.nunlocked < 1024) g_profile.unlocked[g_profile.nunlocked++] = product;
}
static int g_everything; /* settings.txt: unlock_everything */
static int unlocked(int product) {
    if (g_everything) return 1;
    for (int i = 0; i < g_profile.nunlocked; i++)
        if (g_profile.unlocked[i] == product) return 1;
    return 0;
}
static void add_part(int bike, int part) {
    if (g_profile.nparts < 2048) g_profile.part[g_profile.nparts].bike = bike, g_profile.part[g_profile.nparts++].part = part;
}
#define GIVEN 1000 /* + the model: the ids of the vehicles that only the setting gives */
static void given_read(void); static void profile_save(void); static void give_vehicles(void);
/* also while the menus are up (Options): the vehicles come and go with it */
void events_unlock(int everything) {
    if (g_everything == everything) return;
    if (!g_profile.open) { g_everything = everything; return; }
    if (everything) { g_everything = 1; given_read(); give_vehicles(); profile_save(); return; }
    profile_save(); g_everything = 0; int n = 0;
    for (int i = 0; i < g_profile.nbikes; i++) if (g_profile.bike[i].id < GIVEN) g_profile.bike[n++] = g_profile.bike[i];
    g_profile.nbikes = n; n = 0;
    for (int i = 0; i < g_profile.nparts; i++) if (g_profile.part[i].bike < GIVEN) g_profile.part[n++] = g_profile.part[i];
    g_profile.nparts = n; give_vehicles(); profile_save();
}
/* the game's own bikes of a new player */
static void default_bikes(void) {
    g_profile.nbikes = g_profile.nparts = 0;
    for (const row* r = next("PlayerVehicle", NULL); r && g_profile.nbikes < 128; r = next("PlayerVehicle", r)) {
        const int k = g_profile.nbikes++, id = integer(r, "PlayerVehicleId", -1);
        g_profile.bike[k].id = id;
        g_profile.bike[k].model = integer(r, "VehicleModelId", -1);
        const row* t = by("PlayerVehicleTuning", "PlayerVehicleId", id);
        g_profile.bike[k].tuned = t != NULL;
        for (int i = 0; t && i < 8; i++) g_profile.bike[k].tune[i] = integer(t, TUNE_COLUMNS[i], 0);
    }
    for (const row* r = next("PlayerVehicleParts", NULL); r; r = next("PlayerVehicleParts", r))
        add_part(integer(r, "PlayerVehicleId", -1), integer(r, "VehiclePartId", -1));
    g_profile.last = integer(next("PlayerRider", NULL), "LastEquippedVehicle", 0);
}
static void default_worn(void) {
    for (const row* r = next("PlayerRiderGear", NULL); r && g_profile.nworn < 32; r = next("PlayerRiderGear", r))
        g_profile.worn[g_profile.nworn++] = integer(r, "RiderGearId", -1);
}
static void default_owned(void) {
    for (const row* r = next("PlayerAssetsPurchased", NULL); r; r = next("PlayerAssetsPurchased", r)) own(integer(r, "StoreAssetId", -1));
}
static void bikes_out(FILE* f, int given) {
    for (int i = 0; i < g_profile.nbikes; i++) {
        if ((g_profile.bike[i].id >= GIVEN) != given) continue;
        fprintf(f, "bike %d\nmodel %d\n", g_profile.bike[i].id, g_profile.bike[i].model);
        for (int k = 0; g_profile.bike[i].tuned && k < 8; k++) fprintf(f, "tune%d %d\n", k, g_profile.bike[i].tune[k]);
    }
    for (int i = 0; i < g_profile.nparts; i++) if ((g_profile.part[i].bike >= GIVEN) == given) fprintf(f, "onbike %d\npart %d\n", g_profile.part[i].bike, g_profile.part[i].part);
}
/* the parts and tuning of vehicles that only the setting gives: beside the profile, which stays as it was earned */
static void given_path(char* out, size_t size) {
    snprintf(out, size, "%s", g_profile.path);
    char* dot = strrchr(out, '.');
    if (dot) *dot = 0;
    strncat(out, "-given.txt", size - strlen(out) - 1);
}
static void profile_save(void) {
    char part[540];
    if (g_everything) {
        given_path(part, sizeof part);
        FILE* f = fopen(part, "w");
        if (f) { bikes_out(f, 1); fclose(f); }
    }
    snprintf(part, sizeof part, "%s.new", g_profile.path);
    FILE* f = fopen(part, "w");
    if (!f) { say("profile not saved: %s", part); return; }
    fprintf(f, "balance %d\n", g_profile.balance);
    for (int i = 0; i < g_profile.nworn; i++) fprintf(f, "wear %d\n", g_profile.worn[i]);
    for (int i = 0; i < g_profile.nowned; i++) fprintf(f, "own %d\n", g_profile.owned[i]);
    for (int i = 0; i < g_profile.nunlocked; i++) fprintf(f, "unlock %d\n", g_profile.unlocked[i]);
    bikes_out(f, 0);
    fprintf(f, "ride %d\n", g_profile.last);
    for (int i = 0; i < g_profile.nseries; i++) fprintf(f, "series %d\nbest %d\n", g_profile.series[i].id, g_profile.series[i].best);
    if (fclose(f) || rename(part, g_profile.path)) say("profile not saved: %s", g_profile.path);
}
static void give_vehicles(void);
static void profile_read(FILE* f) {
    char key[16];
    int value, onbike = -1;
    while (fscanf(f, "%15s %d", key, &value) == 2) {
        if (!strcmp(key, "balance")) g_profile.balance = value;
        else if (!strcmp(key, "wear") && g_profile.nworn < 32) g_profile.worn[g_profile.nworn++] = value;
        else if (!strcmp(key, "own")) own(value);
        else if (!strcmp(key, "unlock")) unlock(value);
        else if (!strcmp(key, "bike") && g_profile.nbikes < 128) g_profile.bike[g_profile.nbikes++].id = value;
        else if (!strcmp(key, "model") && g_profile.nbikes) g_profile.bike[g_profile.nbikes - 1].model = value;
        else if (!strncmp(key, "tune", 4) && g_profile.nbikes && key[4] >= '0' && key[4] <= '7') {
            g_profile.bike[g_profile.nbikes - 1].tune[key[4] - '0'] = value;
            g_profile.bike[g_profile.nbikes - 1].tuned = 1;
        } else if (!strcmp(key, "onbike")) onbike = value;
        else if (!strcmp(key, "part")) add_part(onbike, value);
        else if (!strcmp(key, "ride")) g_profile.last = value;
        else if (!strcmp(key, "series") && g_profile.nseries < 128) g_profile.series[g_profile.nseries++].id = value;
        else if (!strcmp(key, "best") && g_profile.nseries) g_profile.series[g_profile.nseries - 1].best = value;
    }
    fclose(f);
}
static void given_read(void) {
    char given[540]; given_path(given, sizeof given); FILE* f = fopen(given, "r"); if (f) profile_read(f);
}
void events_profile(const char* path) {
    if (g_profile.open || !g_nrows) return;
    snprintf(g_profile.path, sizeof g_profile.path, "%s", path);
    FILE* f = fopen(path, "r");
    if (f) {
        profile_read(f);
        if (!g_profile.nbikes) default_bikes(); /* a file may hold only what differs: the rest as a new player */
        if (!g_profile.nworn) default_worn();
        if (!g_profile.nowned) default_owned();
    } else { /* the game's own new player */
        g_profile.balance = integer(next("PlayerRider", NULL), "AccountBalance", 0);
        default_worn();
        default_owned();
        default_bikes();
    }
    /* the new player's products always; a file holds what has been added */
    for (const row* r = next("PlayerProductsUnlocked", NULL); r; r = next("PlayerProductsUnlocked", r)) unlock(integer(r, "StoreProductId", -1));
    g_profile.open = 1;
    if (g_everything) given_read();
    give_vehicles();
    say("profile: %d credits, %d items owned, %d worn", g_profile.balance, g_profile.nowned, g_profile.nworn);
}
int events_balance(void) { return g_profile.balance; }

int events_gear_types(int* ids, const char** keys, int max) {
    static const int order[] = {3, 1, 4, 2, 11, 9};
    static char names[6][64];
    int n = 0;
    for (int i = 0; i < 6 && n < max; i++) {
        const char* factory = text(by("RiderGearType", "RiderGearTypeId", order[i]), "FactoryName");
        if (!factory) continue;
        snprintf(names[i], sizeof names[i], "STR_RIDERGEARTYPE_%s", factory);
        for (char* c = names[i]; *c; c++)
            if (*c >= 'a' && *c <= 'z') *c -= 32;
        ids[n] = order[i];
        keys[n++] = names[i];
    }
    return n;
}
static const row* product_of_asset(int asset) {
    return by("StoreProducts", "StoreProductId", integer(by("StoreAssets", "StoreAssetId", asset), "StoreProductId", -1));
}
int events_gear_type(int gear) { return integer(by("RiderGear", "RiderGearId", gear), "RiderGearTypeId", -1); }
int events_worn(int gear) {
    for (int i = 0; i < g_profile.nworn; i++)
        if (g_profile.worn[i] == gear) return 1;
    return 0;
}
int events_gear_list(int type_id, int parent, gar_product* out, int max) {
    int n = 0;
    for (const row* r = NULL; (r = with("RiderGear", "RiderGearTypeId", type_id, r));) {
        const int asset = integer(r, "StoreAssetId", -1);
        const row* sp = product_of_asset(asset);
        if (!sp || integer(sp, "Hidden", 0)) continue;
        const int line = integer(sp, "ParentStoreProductId", -1), price = integer(sp, "Price", 0);
        if (parent >= 0 && line != parent) continue;
        gar_product p = {integer(sp, "StoreProductId", -1), line, asset, integer(r, "RiderGearId", -1), 0, price == 0 || g_everything || owned(asset), price};
        if (parent < 0 && line >= 0) { /* one entry a line */
            int seen = 0;
            for (int i = 0; i < n; i++) seen |= out[i].children && out[i].product == line;
            if (seen) continue;
            p = (gar_product){line, -1, -1, -1, 1, 0, 0};
        }
        if (n < max) out[n++] = p;
    }
    return n;
}
int events_buy(int asset, int price) {
    if (!g_profile.open || g_profile.balance - price < 0) return 0;
    g_profile.balance -= price;
    own(asset);
    profile_save();
    return 1;
}
/* the worn item of this type becomes `gear`; a chest protector and a neck brace exclude each other: 322 "No Neckbrace",
 * 13 "No Chest Protector" */
void events_wear(int gear) {
    if (!g_profile.open) return;
    const int type = events_gear_type(gear), other = type == 9 ? 11 : type == 11 ? 9 : -1;
    int added = 0;
    for (int i = 0; i < g_profile.nworn; i++) {
        const int t = events_gear_type(g_profile.worn[i]);
        if (t == type && !added) g_profile.worn[i] = gear, added = 1;
        else if (t == other) g_profile.worn[i] = other == 11 ? 322 : 13;
    }
    if (!added && g_profile.nworn < 32) g_profile.worn[g_profile.nworn++] = gear;
    profile_save();
}
int events_product_icon(int product) {
    const int brand = integer(by("StoreProducts", "StoreProductId", product), "BrandId", -1);
    return brand < 0 ? -1 : integer(by("Brand", "BrandId", brand), "BrandIconId", -1);
}

/* ---- My Rides (GarageMyRides.lua) ---- */
int events_bike_types(int* ids, const char** keys, int max) {
    static const int order[] = {2, 3, 4, 11, 14, 12, 15};
    int n = 0;
    for (int i = 0; i < 7 && n < max; i++) {
        ids[n] = order[i];
        keys[n++] = text(by("VehicleType", "VehicleTypeId", order[i]), "Name");
    }
    return n;
}
int events_shop_bikes(int type, gar_bike* out, int max) {
    int n = 0;
    for (const row* m = NULL; n < max && (m = with("VehicleModel", "VehicleTypeId", type, m));) {
        const int model = integer(m, "VehicleModelId", -1);
        const row* sp = product_of_asset(integer(m, "StoreAssetId", -1));
        if (!sp || integer(sp, "Hidden", 0)) continue;
        gar_bike b = {model, -1, 0, integer(sp, "Price", 0), 0, title_of_model(model)};
        for (int i = 0; i < g_profile.nbikes; i++)
            if (g_profile.bike[i].model == model) b.id = g_profile.bike[i].id;
        b.equipped = b.id >= 0 && b.id == g_profile.last;
        b.locked = b.id < 0 && !unlocked(integer(sp, "StoreProductId", -1));
        out[n++] = b;
    }
    return n;
}
int events_model_product(int model) {
    return integer(product_of_asset(integer(model_row(model), "StoreAssetId", -1)), "StoreProductId", -1);
}
int events_model_parts(int model, int* ids, int max) {
    int n = 0;
    for (const row* r = NULL; n < max && (r = with("VehicleModelParts", "VehicleModelId", model, r));)
        if (integer(r, "Default", 0)) ids[n++] = integer(r, "VehiclePartId", -1);
    return n;
}
void events_ride(int vehicle_id) {
    if (!g_profile.open || player_model(vehicle_id) < 0) return;
    g_profile.last = vehicle_id;
    profile_save();
}
/* the model with its standard parts and their tuning (VehiclePerformanceDisplay's default assignment) */
static int add_bike(int model, int id) {
    int parts[64];
    const int np = events_model_parts(model, parts, 64);
    if (!np || g_profile.nbikes >= 128) return 0;
    const int k = g_profile.nbikes++;
    g_profile.bike[k].id = id;
    g_profile.bike[k].model = model;
    g_profile.bike[k].tuned = 1;
    memset(g_profile.bike[k].tune, 0, sizeof g_profile.bike[k].tune);
    g_profile.bike[k].tune[6] = g_profile.bike[k].tune[7] = 50;
    for (int i = 0; i < np; i++) {
        add_part(id, parts[i]);
        const row* part = by("VehiclePart", "VehiclePartId", parts[i]);
        const char* what = text(by("VehiclePartType", "VehiclePartTypeId", integer(part, "VehiclePartTypeId", -1)), "TuningAttribute");
        const int a = !what ? -1 : !strcasecmp(what, "engine") ? 0 : !strcasecmp(what, "suspension") ? 2 : !strcasecmp(what, "tires") ? 4 : -1;
        if (a >= 0) {
            g_profile.bike[k].tune[a] = integer(part, "DefaultTuneAttribute1", 0);
            g_profile.bike[k].tune[a + 1] = integer(part, "DefaultTuneAttribute2", 0);
        }
    }
    return 1;
}
static void give_vehicles(void) {
    int given = 0;
    for (const row* m = next("VehicleModel", NULL); g_everything && m; m = next("VehicleModel", m)) {
        const int model = integer(m, "VehicleModelId", -1);
        const row* sp = product_of_asset(integer(m, "StoreAssetId", -1));
        int has = 0;
        for (int i = 0; i < g_profile.nbikes; i++) has |= g_profile.bike[i].model == model;
        if (!has && sp && !integer(sp, "Hidden", 0)) given += add_bike(model, GIVEN + model);
    }
    if (g_profile.nbikes && player_model(g_profile.last) < 0) g_profile.last = g_profile.bike[0].id; /* ridden last, but the setting is off now */
    if (given) say("%d vehicles unlocked", given);
}
/* it is ridden next */
int events_buy_bike(int model) {
    const row* m = model_row(model);
    const row* sp = m ? product_of_asset(integer(m, "StoreAssetId", -1)) : NULL;
    const int price = integer(sp, "Price", 0);
    if (!g_profile.open || !sp || g_profile.balance - price < 0) return 0;
    int id = 0;
    for (int i = 0; i < g_profile.nbikes; i++)
        if (g_profile.bike[i].id < GIVEN && g_profile.bike[i].id >= id) id = g_profile.bike[i].id + 1;
    if (!add_bike(model, id)) return 0;
    g_profile.balance -= price;
    own(integer(m, "StoreAssetId", -1));
    g_profile.last = id;
    profile_save();
    return 1;
}

/* ---- a vehicle's parts and tuning (GarageVehicleCustomize.lua, GarageVehicleTuning.lua): the one ridden last ---- */
static const row* part_type(int part) { return by("VehiclePartType", "VehiclePartTypeId", integer(by("VehiclePart", "VehiclePartId", part), "VehiclePartTypeId", -1)); }
static int tune_column(const char* what) { return !what ? -1 : !strcasecmp(what, "engine") ? 0 : !strcasecmp(what, "suspension") ? 2 : !strcasecmp(what, "tires") ? 4 : -1; }
int events_part_types(int model, gar_part_type* out, int max) {
    static const int order[] = {11, 23, 22, 7, 12, 9, 16, 10, 1, 15, 8, 3};
    int n = 0, rank[32];
    for (const row* r = NULL; (r = with("VehicleModelParts", "VehicleModelId", model, r));) {
        const row* t = part_type(integer(r, "VehiclePartId", -1));
        const char* factory = t ? text(t, "FactoryName") : NULL;
        const int id = integer(t, "VehiclePartTypeId", -1);
        if (!factory || !integer(t, "AllowCustomization", 0) || !strcmp(factory, "Frame")) continue;
        int i = 0, at = 1000 + id;
        while (i < n && out[i].type != id) i++;
        if (i < n || n >= max || n >= 32) continue;
        for (int k = 0; k < 12; k++) if (order[k] == id) at = k;
        for (i = n++; i > 0 && rank[i - 1] > at; i--) out[i] = out[i - 1], rank[i] = rank[i - 1];
        rank[i] = at;
        out[i].type = id;
        out[i].tuning = tune_column(text(t, "TuningAttribute"));
        snprintf(out[i].factory, sizeof out[i].factory, "%s", factory);
        snprintf(out[i].key, sizeof out[i].key, "STR_VEHICLEPARTTYPE_%s", factory);
        for (char* c = out[i].key; *c; c++) if (*c >= 'a' && *c <= 'z') *c -= 32;
    }
    return n;
}
int events_part_list(int model, int type, int parent, gar_product* out, int max) {
    int n = 0;
    for (const row* r = NULL; (r = with("VehicleModelParts", "VehicleModelId", model, r));) {
        const int part = integer(r, "VehiclePartId", -1), asset = integer(r, "StoreAssetId", -1);
        if (integer(by("VehiclePart", "VehiclePartId", part), "VehiclePartTypeId", -1) != type) continue;
        const row* sp = product_of_asset(asset);
        if (!sp || integer(sp, "Hidden", 0)) continue;
        const int line = integer(sp, "ParentStoreProductId", -1), price = integer(sp, "Price", 0);
        if (parent >= 0 && line != parent) continue;
        gar_product p = {integer(sp, "StoreProductId", -1), line, asset, part, 0, price == 0 || g_everything || owned(asset), price};
        if (parent < 0 && line >= 0) { /* one entry a line */
            int seen = 0;
            for (int i = 0; i < n; i++) seen |= out[i].children && out[i].product == line;
            if (seen) continue;
            p = (gar_product){line, -1, -1, -1, 1, 0, 0};
        }
        if (n < max) out[n++] = p;
    }
    return n;
}
int events_fitted(int part) {
    for (int i = 0; i < g_profile.nparts; i++)
        if (g_profile.part[i].bike == g_profile.last && g_profile.part[i].part == part) return 1;
    return 0;
}
int events_part_tune(int part, int which) { return integer(by("VehiclePart", "VehiclePartId", part), which ? "DefaultTuneAttribute2" : "DefaultTuneAttribute1", 0); }
void events_fit(int part) {
    if (!g_profile.open) return;
    const row* t = part_type(part);
    const int type = integer(t, "VehiclePartTypeId", -1), column = tune_column(text(t, "TuningAttribute"));
    int i = 0;
    while (i < g_profile.nparts && (g_profile.part[i].bike != g_profile.last || integer(by("VehiclePart", "VehiclePartId", g_profile.part[i].part), "VehiclePartTypeId", -1) != type)) i++;
    if (i < g_profile.nparts) g_profile.part[i].part = part;
    else add_part(g_profile.last, part);
    int tune[8];
    if (column >= 0 && events_tuning(tune)) {
        tune[column] = events_part_tune(part, 0);
        tune[column + 1] = events_part_tune(part, 1);
        events_tune(tune);
    } else profile_save();
}
int events_tuning(int tune[8]) {
    for (int i = 0; i < g_profile.nbikes; i++)
        if (g_profile.bike[i].id == g_profile.last && g_profile.bike[i].tuned) { memcpy(tune, g_profile.bike[i].tune, 8 * sizeof *tune); return 1; }
    return 0;
}
void events_tune(const int tune[8]) {
    for (int i = 0; i < g_profile.nbikes; i++)
        if (g_profile.bike[i].id == g_profile.last) { memcpy(g_profile.bike[i].tune, tune, 8 * sizeof *tune); g_profile.bike[i].tuned = 1; }
    profile_save();
}

/* the profile as the core takes it (rx_session_profile_import): complete rows of the five Player tables */
static int cell(rx_profile_cell* out, int n, int max, const char* table, int r, const char* column, int value) {
    if (n >= max) return n;
    memset(&out[n], 0, sizeof out[n]);
    snprintf(out[n].table, sizeof out[n].table, "%s", table);
    snprintf(out[n].column, sizeof out[n].column, "%s", column);
    out[n].row = r;
    out[n].value = value;
    return n + 1;
}
int events_profile_cells(rx_profile_cell* out, int max) {
    if (!g_profile.open) return 0;
    int n = 0;
    n = cell(out, n, max, "PlayerRider", 0, "LastEquippedVehicle", g_profile.last);
    n = cell(out, n, max, "PlayerRider", 0, "LastRiderId", 0);
    n = cell(out, n, max, "PlayerRider", 0, "LastRiderGearSetId", -1);
    n = cell(out, n, max, "PlayerRider", 0, "AccountBalance", g_profile.balance);
    for (int i = 0; i < g_profile.nworn; i++) n = cell(out, n, max, "PlayerRiderGear", i, "RiderGearId", g_profile.worn[i]);
    int tuned = 0;
    for (int i = 0; i < g_profile.nbikes; i++) {
        n = cell(out, n, max, "PlayerVehicle", i, "PlayerVehicleId", g_profile.bike[i].id);
        n = cell(out, n, max, "PlayerVehicle", i, "VehicleModelId", g_profile.bike[i].model);
        if (!g_profile.bike[i].tuned) continue;
        n = cell(out, n, max, "PlayerVehicleTuning", tuned, "PlayerVehicleId", g_profile.bike[i].id);
        for (int k = 0; k < 8; k++) n = cell(out, n, max, "PlayerVehicleTuning", tuned, TUNE_COLUMNS[k], g_profile.bike[i].tune[k]);
        tuned++;
    }
    for (int i = 0; i < g_profile.nparts; i++) {
        n = cell(out, n, max, "PlayerVehicleParts", i, "PlayerVehicleId", g_profile.part[i].bike);
        n = cell(out, n, max, "PlayerVehicleParts", i, "VehiclePartId", g_profile.part[i].part);
    }
    return n < max ? n : 0;
}
