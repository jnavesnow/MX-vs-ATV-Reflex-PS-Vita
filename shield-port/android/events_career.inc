/* ---- MotoCareer (RaceAndRide.lua, RaceAndRideEvents.lua): the Tour series by group. The rules of a race, its points,
 * winnings and unlocks are the core's own (career.inc drives it); this is what the two pages show, and what is taken back
 * from the core's profile afterwards. ---- */
#define CHALLENGES_PRODUCT 2904 /* its page is not built */

static int series_best(int id) {
    for (int i = 0; i < g_profile.nseries; i++)
        if (g_profile.series[i].id == id) return g_profile.series[i].best;
    return 1000;
}
static int product_column(int product, const char* column) { return integer(by("StoreProducts", "StoreProductId", product), column, -1); }
static int series_group(const row* r) { return product_column(integer(r, "StoreProductId", -1), "ParentStoreProductId"); }
static int is_tour(const row* r) {
    const char* owner = text(r, "SeriesOwner");
    return integer(r, "SeriesId", -1) >= 0 && owner && !strcmp(owner, "Tour");
}

int events_career_groups(gar_series* out, int max) {
    int n = 0;
    for (const row* r = next("Series", NULL); r; r = next("Series", r)) {
        const int group = series_group(r);
        if (!is_tour(r) || group < 0 || group == CHALLENGES_PRODUCT) continue;
        int k = 0;
        while (k < n && out[k].product != group) k++;
        if (k == n) {
            if (n >= max) continue;
            memset(&out[n], 0, sizeof out[n]);
            out[n].product = group;
            out[n].id = -1;
            out[n].icon = product_column(group, "IconId");
            out[n].locked = !unlocked(group);
            out[n].placing = 0;
            out[n++].key = events_title_key(group);
        }
        out[k].sort = integer(r, "SortValue", 1000);
        if (series_best(integer(r, "SeriesId", -1)) != 0) out[k].placing = 1000;
    }
    /* SeriesSort: unlocked first, then by the series' sort value */
    for (int i = 1; i < n; i++)
        for (int k = i; k && (out[k - 1].locked > out[k].locked || (out[k - 1].locked == out[k].locked && out[k - 1].sort > out[k].sort)); k--) {
            const gar_series t = out[k];
            out[k] = out[k - 1];
            out[k - 1] = t;
        }
    return n;
}

int events_career_series(int group, gar_series* out, int max) {
    int n = 0;
    const int mine = type_of_model(player_model(events_last_vehicle()));
    for (const row* r = next("Series", NULL); r && n < max; r = next("Series", r)) {
        if (!is_tour(r) || series_group(r) != group) continue;
        gar_series* s = &out[n++];
        memset(s, 0, sizeof *s);
        s->id = integer(r, "SeriesId", -1);
        s->product = integer(r, "StoreProductId", -1);
        s->icon = product_column(s->product, "IconId");
        s->locked = !unlocked(s->product) || !unlocked(group);
        s->placing = series_best(s->id);
        s->key = events_title_key(s->product);
        const int vclass = integer(r, "VehicleClassId", -1);
        s->class_key = text(by("VehicleClass", "VehicleClassId", vclass), "Name");
        for (const row* t = next("VehicleClassType", NULL); t; t = next("VehicleClassType", t))
            if (integer(t, "VehicleClassId", -1) == vclass && integer(t, "VehicleTypeId", -1) == mine) s->fits = 1;
        const char* ai = text(r, "SeriesAIFormat");
        const char* format = text(r, "SeriesFormat");
        if (ai && !strcmp(ai, "Rival")) snprintf(s->format_key, sizeof s->format_key, "STR_MXSERIESAIFORMAT_RIVAL");
        else {
            snprintf(s->format_key, sizeof s->format_key, "STR_MXSERIESFORMAT_%s", format ? format : "");
            for (char* c = s->format_key; *c; c++) *c = (char)toupper((unsigned char)*c);
        }
    }
    return n;
}

/* the series' first event as an event choice; 0 when this viewer cannot run it yet */
int events_career_choice(int id, ev_choice* out, gar_series_event* what) {
    const row* r = by("Series", "SeriesId", id);
    const row* at = by("SeriesEventLocations", "SeriesId", id);
    const int type = integer(r, "EventTypeId", -1), location = integer(at, "EventLocationId", -1);
    int track = integer(at, "TrackId", 0);
    if (track < 0) track = 0;
    const char* format = text(r, "SeriesFormat");
    /* Section Race has an event type of its own, which the arcade does not list: a national's defaults on its own track */
    ev_type section = {0};
    section.type_id = type;
    snprintf(section.activity, sizeof section.activity, "National");
    int listed = 0;
    for (int i = 0; i < g_ntypes; i++) listed |= g_types[i].type_id == type;
    for (int i = 0; i < g_ntypes + 1; i++) {
        const ev_type* t = i < g_ntypes ? &g_types[i] : &section;
        if (t->type_id != type || (i == g_ntypes && (listed || !format || strcmp(format, "SectionRace")))) continue;
        static ev_location l[64];
        const int n = events_locations(type, l, 64);
        for (int k = 0; k < n; k++) {
            if (l[k].location_id != location || l[k].track_id != track) continue;
            if (what) {
                what->preview = l[k].preview;
                what->place_key = events_title_key(l[k].store_product);
            }
            if (!out) return 1;
            events_default_choice(t, &l[k], out);
            out->series = id;
            return format && /* Freestyle's judges are not built */ strcmp(t->activity, "Freestyle") && strcmp(t->activity, "FreeRide");
        }
    }
    return 0;
}

/* the core's profile after a race (rx_player_snapshot_types.h): winnings, what it unlocked and gave, and the series' places */
typedef struct {
    const rx_player_snapshot_table* table;
    const rx_player_snapshot_column* columns;
    const rx_player_snapshot_cell* cells;
    uint32_t tables;
} snapshot;
static int snap_rows(const snapshot* s, const char* name, const rx_player_snapshot_table** t) {
    for (uint32_t i = 0; i < s->tables; i++)
        if (!strncmp(s->table[i].name, name, sizeof s->table[i].name)) {
            *t = &s->table[i];
            return (int)s->table[i].rows;
        }
    return 0;
}
static int snap_value(const snapshot* s, const rx_player_snapshot_table* t, int r, const char* column, int def) {
    for (uint32_t c = 0; c < t->column_count; c++)
        if (!strncmp(s->columns[t->column_first + c].name, column, 32)) return (int)s->cells[t->cell_first + (uint32_t)r * t->column_count + c].bits;
    return def;
}
int events_career_take(const void* data, unsigned bytes) {
    const rx_player_snapshot_header* h = data;
    if (!g_profile.open || bytes < sizeof *h || h->magic != RX_PLAYER_SNAPSHOT_MAGIC || h->total_bytes > bytes) return 0;
    snapshot s;
    s.tables = h->tables;
    s.table = (const void*)(h + 1);
    s.columns = (const void*)(s.table + h->tables);
    s.cells = (const void*)(s.columns + h->columns);
    if ((const char*)(s.cells + h->cells) > (const char*)data + bytes) return 0;
    const rx_player_snapshot_table* t;
    if (snap_rows(&s, "PlayerRider", &t)) g_profile.balance = snap_value(&s, t, 0, "AccountBalance", g_profile.balance);
    for (int i = 0, n = snap_rows(&s, "PlayerProductsUnlocked", &t); i < n; i++) unlock(snap_value(&s, t, i, "StoreProductId", -1));
    for (int i = 0, n = snap_rows(&s, "PlayerAssetsPurchased", &t); i < n; i++) own(snap_value(&s, t, i, "StoreAssetId", -1));
    for (int i = 0, n = snap_rows(&s, "PlayerSeriesStatus", &t); i < n; i++) {
        const int id = snap_value(&s, t, i, "SeriesId", -1), best = snap_value(&s, t, i, "BestPlaceFinish", 1000);
        int k = 0;
        while (k < g_profile.nseries && g_profile.series[k].id != id) k++;
        if (k == g_profile.nseries && k < 128) g_profile.nseries++;
        if (k < 128) g_profile.series[k].id = id, g_profile.series[k].best = best;
    }
    /* a reward vehicle: the bikes it has that the garage has not */
    const rx_player_snapshot_table* parts;
    const int np = snap_rows(&s, "PlayerVehicleParts", &parts);
    for (int i = 0, n = snap_rows(&s, "PlayerVehicle", &t); i < n; i++) {
        const int id = snap_value(&s, t, i, "PlayerVehicleId", -1), model = snap_value(&s, t, i, "VehicleModelId", -1);
        if (player_model(id) >= 0 || g_profile.nbikes >= 128) continue;
        const int k = g_profile.nbikes++;
        memset(&g_profile.bike[k], 0, sizeof g_profile.bike[k]);
        g_profile.bike[k].id = id;
        g_profile.bike[k].model = model;
        for (int p = 0; p < np; p++)
            if (snap_value(&s, parts, p, "PlayerVehicleId", -1) == id) add_part(id, snap_value(&s, parts, p, "VehiclePartId", -1));
    }
    profile_save();
    return 1;
}

static void career_path(char* out, size_t n) {
    const char* slash = strrchr(g_profile.path, '/');
    snprintf(out, n, "%.*s/career.bin", slash ? (int)(slash - g_profile.path) : 1, slash ? g_profile.path : ".");
}
void* events_career_load(unsigned* bytes) {
    char path[560];
    career_path(path, sizeof path);
    FILE* f = g_profile.open ? fopen(path, "rb") : NULL;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    void* data = n > 0 ? malloc((size_t)n) : NULL;
    if (data && fread(data, 1, (size_t)n, f) != (size_t)n) { free(data); data = NULL; }
    fclose(f);
    *bytes = data ? (unsigned)n : 0;
    return data;
}
int events_career_store(const void* data, unsigned bytes) {
    char path[560], fresh[580];
    if (!g_profile.open) return 0;
    career_path(path, sizeof path);
    snprintf(fresh, sizeof fresh, "%s.new", path);
    FILE* f = fopen(fresh, "wb");
    if (!f) return 0;
    const int ok = fwrite(data, 1, bytes, f) == bytes;
    return !fclose(f) && ok && !rename(fresh, path);
}
