#include "events.h"
#include "rx_api.h"
#include "rx_player_snapshot_types.h"
#include <ctype.h>

#include <android/log.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "fmt_bxml.h"
#include "fmt_db.h"

#define say(...) __android_log_print(ANDROID_LOG_INFO, "rxview", __VA_ARGS__)

/* every Row of every table of every loaded tbldata document, by table name */
typedef struct { const fmt_bxml* doc; const char* table; int node; } row;
static row* g_rows;
static int g_nrows, g_cap;

static void add_document(const fmt_bxml* d) {
    for (int i = 0; i < (int)fmt_bxml_node_count(d); i++) {
        if (strcmp(fmt_bxml_tag(d, i), "Table")) continue;
        const int name = fmt_bxml_find_child(d, i, "Name"), rows = fmt_bxml_find_child(d, i, "Rows");
        fmt_bxml_value v;
        if (name < 0 || rows < 0 || fmt_bxml_node_value(d, name, &v) || v.kind != FMT_BX_STRING) continue;
        for (int k = 0; k < fmt_bxml_child_count(d, rows); k++) {
            if (g_nrows == g_cap) {
                g_cap = g_cap ? g_cap * 2 : 4096;
                g_rows = realloc(g_rows, (size_t)g_cap * sizeof *g_rows);
            }
            row r = {d, v.str, fmt_bxml_child(d, rows, k)};
            g_rows[g_nrows++] = r;
        }
    }
}

static const char* text(const row* r, const char* column) { return r ? fmt_bxml_attr_str(r->doc, r->node, column) : NULL; }
static float number(const row* r, const char* column, float def) {
    if (!r) return def;
    const char* s = text(r, column);
    return s ? (*s ? (float)atof(s) : def) : fmt_bxml_attr_f32(r->doc, r->node, column, def);
}
static int integer(const row* r, const char* column, int def) {
    if (!r) return def;
    const char* s = text(r, column);
    return s ? (*s ? atoi(s) : def) : fmt_bxml_attr_i32(r->doc, r->node, column, def);
}
/* the next row of a table after `from` (NULL: the first) */
static const row* next(const char* table, const row* from) {
    for (int i = from ? (int)(from - g_rows) + 1 : 0; i < g_nrows; i++)
        if (!strcmp(g_rows[i].table, table)) return &g_rows[i];
    return NULL;
}
static const row* by(const char* table, const char* column, int value) {
    for (const row* r = next(table, NULL); r; r = next(table, r))
        if (integer(r, column, -1) == value) return r;
    return NULL;
}

static fmt_install* g_in;
static struct {
    int open, balance, nworn, nowned;
    int worn[32], owned[1024]; /* RiderGear ids; StoreAsset ids */
    int nbikes, nparts, nunlocked, last;
    int nseries;
    struct { int id, best; } series[128];
    struct { int id, model, tuned, tune[8]; } bike[128]; /* PlayerVehicle and PlayerVehicleTuning */
    struct { int bike, part; } part[2048];               /* PlayerVehicleParts */
    int unlocked[1024];                                  /* StoreProduct ids */
    char path[512];
} g_profile;
static int installed(const char* level) { return fmt_install_has_db(g_in, level); }

static ev_type g_types[7];
static int g_ntypes;

int events_load(fmt_install* in) {
    static const char* const databases[] = {"MXTables_Default", "MXTables_DLC003", "MXTables_DLC004", "MXTables_DLC005"};
    if (g_nrows) return 1;
    g_in = in;
    for (unsigned k = 0; k < 4; k++) {
        if (!fmt_install_has_db(in, databases[k])) continue;
        const fmt_database* db = fmt_install_db(in, databases[k]);
        for (int p = 0; db && p < db->npackages; p++)
            for (int a = 0; a < db->packages[p].nassets; a++) {
                const fmt_asset* asset = &db->packages[p].assets[a];
                fmt_buf b = {0};
                if (strcmp(asset->type, "tbldata") || fmt_install_read(in, asset, &b)) continue;
                const fmt_bxml* d = fmt_bxml_parse(b.data, b.size); /* kept for the run */
                if (d) add_document(d);
                fmt_buf_free(&b);
            }
    }
    static const char* const order[7] = {"FreeRide", "National", "Supercross", "Terracross", "Freestyle", "Powercross", "WaypointRace"};
    for (int i = 0; i < 7; i++)
        for (const row* r = next("EventType", NULL); r; r = next("EventType", r)) {
            const char* a = text(r, "ActivityName");
            if (!a || strcasecmp(a, order[i])) continue;
            ev_type* t = &g_types[g_ntypes++];
            t->type_id = integer(r, "EventTypeId", -1);
            t->icon = integer(r, "IconId", -1);
            snprintf(t->activity, sizeof t->activity, "%s", order[i]);
            break;
        }
    say("event tables: %d rows, %d event types", g_nrows, g_ntypes);
    return g_ntypes > 0;
}

const ev_type* events_types(int* n) { *n = g_ntypes; return g_types; }

const char* events_string_key(int id) { return text(by("Localization", "LocalizationId", id), "LocalizationKey"); }
const char* events_title_key(int sp) {
    const row* r = by("StoreProducts", "StoreProductId", sp);
    return r ? events_string_key(integer(r, "LocalizationId", -1)) : NULL;
}

const char* events_location_key(int location_id) {
    return events_string_key(integer(by("EventLocation", "EventLocationId", location_id), "LocalizationId", -1));
}

int events_locations(int type_id, ev_location* out, int max) {
    int n = 0;
    for (const row* r = next("EventTypeLocations", NULL); r && n < max; r = next("EventTypeLocations", r)) {
        if (integer(r, "EventTypeId", -1) != type_id) continue;
        const int sp = integer(r, "StoreProductId", -1);
        if (integer(by("StoreProducts", "StoreProductId", sp), "Hidden", 0)) continue;
        ev_location l;
        memset(&l, 0, sizeof l);
        l.type_id = type_id;
        l.store_product = sp;
        l.location_id = integer(r, "EventLocationId", -1);
        l.track_id = integer(r, "TrackId", 0);
        l.poster = integer(r, "PosterIconId", -1);
        l.preview = integer(r, "PreviewIconId", -1);
        l.map = integer(r, "MapIconId", -1);
        l.description = integer(r, "DescriptionLocalizationId", -1);
        l.sort = number(r, "SortValue", 0);
        const char* level = text(by("EventLocation", "EventLocationId", l.location_id), "Filename");
        if (!level || !*level || !installed(level)) continue;
        snprintf(l.level, sizeof l.level, "%s", level);
        int at = n++;
        while (at > 0 && out[at - 1].sort > l.sort) { out[at] = out[at - 1]; at--; } /* by SortValue, ties as listed */
        out[at] = l;
    }
    return n;
}

int events_icon(int icon, const char** database, const char** package, const char** asset) {
    const row* i = by("Icon", "IconId", icon);
    const row* pd = i ? by("AssetPackageDatabase", "PackageDatabaseId", integer(i, "PackageDatabaseId", -1)) : NULL;
    if (!pd) return 0;
    *asset = text(i, "AssetName");
    *package = text(by("AssetPackage", "PackageId", integer(pd, "PackageId", -1)), "PackageName");
    *database = text(by("AssetDatabase", "DatabaseId", integer(pd, "DatabaseId", -1)), "DatabaseName");
    return *asset && *package && *database;
}

void events_durations(int type_id, ev_durations* o) {
    memset(o, 0, sizeof *o);
    const row* r = by("EventTypeDurations", "EventTypeId", type_id);
    if (!r) return;
    const int min = integer(r, "Min", 0), max = integer(r, "Max", 0), inc = integer(r, "Increment", 0), big = integer(r, "BigIncrement", 0), from = integer(r, "BigIncrementStart", 0);
    snprintf(o->type, sizeof o->type, "%s", text(r, "ActivityDurationType") ? text(r, "ActivityDurationType") : "");
    snprintf(o->singular, sizeof o->singular, "%s", text(r, "SingularStringKey") ? text(r, "SingularStringKey") : "");
    snprintf(o->plural, sizeof o->plural, "%s", text(r, "PluralStringKey") ? text(r, "PluralStringKey") : "");
    int v = min;
    o->value[o->n++] = v;
    while (v < from && v < max && inc > 0 && o->n < 40) o->value[o->n++] = v += inc;
    while (v < max && big > 0 && o->n < 40) o->value[o->n++] = v += big;
}

static int default_vehicle_type(void) {
    const row* pv = next("PlayerVehicle", NULL);
    return integer(by("VehicleModel", "VehicleModelId", integer(pv, "VehicleModelId", -1)), "VehicleTypeId", 2);
}
int events_classes(int type_id, int vehicle_type, int* ids, const char** keys, int max) {
    const int want = vehicle_type >= 0 ? vehicle_type : default_vehicle_type();
    int n = 0, size[32];
    for (const row* r = next("EventTypeVehicleClasses", NULL); r && n < max && n < 32; r = next("EventTypeVehicleClasses", r)) {
        if (integer(r, "EventTypeId", -1) != type_id) continue;
        const int cls = integer(r, "VehicleClassId", -1);
        int types = 0, has = 0, seen = 0;
        for (const row* t = next("VehicleClassType", NULL); t; t = next("VehicleClassType", t))
            if (integer(t, "VehicleClassId", -1) == cls) {
                types++;
                has |= integer(t, "VehicleTypeId", -1) == want;
            }
        for (int i = 0; i < n; i++) seen |= ids[i] == cls;
        if (!has || seen) continue;
        int at = n++;
        while (at > 0 && size[at - 1] > types) { ids[at] = ids[at - 1]; keys[at] = keys[at - 1]; size[at] = size[at - 1]; at--; }
        ids[at] = cls;
        size[at] = types;
        keys[at] = text(by("VehicleClass", "VehicleClassId", cls), "Name");
    }
    return n;
}

void events_default_choice(const ev_type* t, const ev_location* l, ev_choice* o) {
    memset(o, 0, sizeof *o);
    snprintf(o->activity, sizeof o->activity, "%s", t->activity);
    snprintf(o->level, sizeof o->level, "%s", l->level);
    o->type_id = t->type_id;
    o->location_id = l->location_id;
    o->track_id = l->track_id;
    o->vehicle_class = -1;
    o->ai_skill = -1;
    if (!strcmp(t->activity, "FreeRide")) return; /* no rules */
    ev_durations d;
    events_durations(t->type_id, &d);
    if (d.n) o->duration = d.value[d.n > 1 ? 1 : 0];
    snprintf(o->duration_type, sizeof o->duration_type, "%s", d.type);
    int ids[8];
    const char* keys[8];
    if (events_classes(t->type_id, -1, ids, keys, 8)) o->vehicle_class = ids[0];
}

int events_parse(const char* s, ev_choice* out) {
    int series = 0; /* "Career/<series id>": a career race (test switch) */
    if (sscanf(s, "Career/%d", &series) == 1) return events_career_choice(series, out, NULL);
    char activity[24] = "", level[64] = "";
    int track = 0, v[4] = {0};
    const int got = sscanf(s, "%23[^/]/%63[^/ \n\r]/%d/%d/%d/%d/%d", activity, level, &track, &v[0], &v[1], &v[2], &v[3]);
    if (got < 2) return 0;
    for (int i = 0; i < g_ntypes; i++) {
        if (strcasecmp(g_types[i].activity, activity)) continue;
        static ev_location l[64];
        const int n = events_locations(g_types[i].type_id, l, 64);
        for (int k = 0; k < n; k++)
            if (!strcasecmp(l[k].level, level) && l[k].track_id == track) {
                events_default_choice(&g_types[i], &l[k], out);
                if (got == 7) { /* .../track/owner/vehicle/gear set/vehicle type */
                    int ids[8];
                    const char* keys[8];
                    out->equip = 1;
                    out->vehicle_owner = v[0];
                    out->vehicle_id = v[1];
                    out->gear_set = v[2];
                    if (out->vehicle_class >= 0 && events_classes(g_types[i].type_id, v[3], ids, keys, 8)) out->vehicle_class = ids[0];
                }
                return 1;
            }
    }
    return 0;
}

/* ---- Vehicle Select (VehicleSelect.lua, as OpenReflex's FrontEndVehicleSelect.cs reads it) ---- */
static int player_vehicles(void) {
    if (g_profile.open) return g_profile.nbikes;
    int n = 0;
    for (const row* r = next("PlayerVehicle", NULL); r; r = next("PlayerVehicle", r)) n++;
    return n;
}
static void player_vehicle(int i, int* id, int* model) {
    if (g_profile.open) { *id = g_profile.bike[i].id; *model = g_profile.bike[i].model; return; }
    const row* r = next("PlayerVehicle", NULL);
    while (r && i--) r = next("PlayerVehicle", r);
    *id = integer(r, "PlayerVehicleId", -1);
    *model = integer(r, "VehicleModelId", -1);
}
static int player_model(int vehicle_id) {
    for (int i = 0, n = player_vehicles(); i < n; i++) {
        int id, model;
        player_vehicle(i, &id, &model);
        if (id == vehicle_id) return model;
    }
    return -1;
}
static const row* model_row(int model) { return by("VehicleModel", "VehicleModelId", model); }
int events_career_choice(int id, ev_choice* out, gar_series_event* what);
static int type_of_model(int model) { return integer(model_row(model), "VehicleTypeId", -1); }
static int ai_model(int ai_vehicle) { return integer(by("AIVehicle", "AIVehicleId", ai_vehicle), "VehicleModelId", -1); }
static const char* factory_of(int vehicle_type) { return text(by("VehicleType", "VehicleTypeId", vehicle_type), "FactoryName"); }
static int drawable(int vehicle_type) {
    const char* f = factory_of(vehicle_type);
    /* TrophyTruck (the Pro Lite and Pro 2), Buggy, Rhino (the UTV): the four-wheelers with a seated driver */
    return f && (!strcmp(f, "MotocrossBike") || !strcmp(f, "Atv") || !strcmp(f, "TrophyTruck") || !strcmp(f, "Buggy") || !strcmp(f, "Rhino"));
}
static int rider_has(int rider, int vehicle_type) {
    if (rider < 0) {
        for (int i = 0, n = player_vehicles(); i < n; i++) {
            int id, model;
            player_vehicle(i, &id, &model);
            if (type_of_model(model) == vehicle_type) return 1;
        }
        return 0;
    }
    for (const row* r = next("AIRiderVehicle", NULL); r; r = next("AIRiderVehicle", r))
        if (integer(r, "AIRiderId", -1) == rider && integer(r, "VehicleTypeId", -1) == vehicle_type) return 1;
    return 0;
}
/* the event's vehicle types: its "Single" classes' types, in VehicleSelect's order */
static int event_types(int type_id, int* out, int max) {
    static const int order[] = {2, 3, 4, 11, 14, 12, 15};
    int found[32], n = 0, m = 0;
    for (const row* r = next("EventTypeVehicleClasses", NULL); r; r = next("EventTypeVehicleClasses", r)) {
        if (integer(r, "EventTypeId", -1) != type_id) continue;
        const int cls = integer(r, "VehicleClassId", -1);
        const char* format = text(by("VehicleClass", "VehicleClassId", cls), "Format");
        if (!format || strcmp(format, "Single")) continue;
        for (const row* t = next("VehicleClassType", NULL); t; t = next("VehicleClassType", t)) {
            if (integer(t, "VehicleClassId", -1) != cls) continue;
            const int v = integer(t, "VehicleTypeId", -1);
            int seen = 0;
            for (int i = 0; i < n; i++) seen |= found[i] == v;
            if (!seen && n < 32) found[n++] = v;
        }
    }
    /* free ride names no class in some installs: every type */
    if (!n)
        for (const row* r = next("VehicleType", NULL); r && n < 32; r = next("VehicleType", r)) found[n++] = integer(r, "VehicleTypeId", -1);
    for (unsigned k = 0; k < sizeof order / sizeof *order; k++)
        for (int i = 0; i < n && m < max; i++)
            if (found[i] == order[k]) out[m++] = found[i];
    return m;
}
int events_rider_types(int type_id, int rider, gar_type* out, int max) {
    int types[16];
    const int nt = event_types(type_id, types, 16);
    int n = 0;
    for (int i = 0; i < nt && n < max; i++) {
        if (!rider_has(rider, types[i])) continue;
        out[n].id = types[i];
        out[n].locked = !drawable(types[i]);
        out[n++].key = text(by("VehicleType", "VehicleTypeId", types[i]), "Name");
    }
    return n;
}
static int rider_order(const void* a, const void* b) { return strcmp(((const gar_rider*)a)->name, ((const gar_rider*)b)->name); }
int events_riders(int type_id, gar_rider* out, int max) {
    gar_type t[16];
    int n = 0;
    if (max > 0 && events_rider_types(type_id, -1, t, 16)) {
        memset(&out[0], 0, sizeof out[0]);
        out[n++].id = -1;
    }
    const int first = n;
    for (const row* r = next("AIRider", NULL); r && n < max; r = next("AIRider", r)) {
        if (!integer(r, "PlayerSelectable", 0)) continue;
        out[n].id = integer(r, "AIRiderId", -1);
        out[n].gear_set = integer(r, "DefaultRiderGearSetId", -1);
        snprintf(out[n].name, sizeof out[n].name, "%s", text(r, "DisplayName") ? text(r, "DisplayName") : "");
        if (events_rider_types(type_id, out[n].id, t, 16)) n++;
    }
    qsort(out + first, (size_t)(n - first), sizeof *out, rider_order);
    return n;
}
static const char* title_of_model(int model) {
    return events_title_key(integer(by("StoreAssets", "StoreAssetId", integer(model_row(model), "StoreAssetId", -1)), "StoreProductId", -1));
}
int events_vehicles(int rider, int vehicle_type, gar_vehicle* out, int max) {
    int n = 0;
    if (rider < 0) {
        for (int i = 0, m = player_vehicles(); i < m && n < max; i++) {
            int id, model;
            player_vehicle(i, &id, &model);
            if (type_of_model(model) != vehicle_type) continue;
            out[n].id = id;
            out[n].model = model;
            out[n++].key = title_of_model(model);
        }
        return n;
    }
    for (const row* r = next("AIRiderVehicle", NULL); r && n < max; r = next("AIRiderVehicle", r)) {
        if (integer(r, "AIRiderId", -1) != rider) continue;
        const int id = integer(r, "AIVehicleId", -1);
        if (type_of_model(ai_model(id)) != vehicle_type) continue;
        out[n].id = id;
        out[n].model = ai_model(id);
        out[n++].key = title_of_model(ai_model(id));
    }
    return n;
}
int events_vehicle_parts(int rider, int vehicle_id, int* ids, int max) {
    int n = 0;
    if (rider < 0 && g_profile.open) {
        for (int i = 0; i < g_profile.nparts && n < max; i++)
            if (g_profile.part[i].bike == vehicle_id) ids[n++] = g_profile.part[i].part;
        return n;
    }
    const char *table = rider < 0 ? "PlayerVehicleParts" : "AIVehicleParts", *column = rider < 0 ? "PlayerVehicleId" : "AIVehicleId";
    for (const row* r = next(table, NULL); r && n < max; r = next(table, r))
        if (integer(r, column, -1) == vehicle_id) ids[n++] = integer(r, "VehiclePartId", -1);
    return n;
}
int events_rider_gear(int rider, int gear_set, int* ids, int max) {
    int n = 0;
    if (rider < 0 && g_profile.open) {
        for (; n < g_profile.nworn && n < max; n++) ids[n] = g_profile.worn[n];
        return n;
    }
    const char* table = rider < 0 ? "PlayerRiderGear" : "RiderGearSetGear";
    for (const row* r = next(table, NULL); r && n < max; r = next(table, r))
        if (rider < 0 || integer(r, "RiderGearSetId", -1) == gear_set) ids[n++] = integer(r, "RiderGearId", -1);
    return n;
}
/* the standard tuning the equipped parts add */
static void part_stats(const int* ids, int n, int out[3][4]) {
    static const char* const attribute[3] = {"engine", "suspension", "tires"};
    for (int i = 0; i < n; i++) {
        const row* part = by("VehiclePart", "VehiclePartId", ids[i]);
        const char* what = text(by("VehiclePartType", "VehiclePartTypeId", integer(part, "VehiclePartTypeId", -1)), "TuningAttribute");
        for (int a = 0; what && a < 3; a++)
            if (!strcasecmp(what, attribute[a])) {
                out[a][2] += integer(part, "DefaultTuneAttribute1", 0);
                out[a][3] += integer(part, "DefaultTuneAttribute2", 0);
            }
    }
}
void events_stats(int rider, int vehicle_id, int out[3][4]) {
    static const char* const base[3][2] = {{"DefaultEngine1", "DefaultEngine2"}, {"DefaultSuspension1", "DefaultSuspension2"}, {"DefaultTire1", "DefaultTire2"}};
    static const char* const tuned[3][2] = {{"Engine1", "Engine2"}, {"Suspension1", "Suspension2"}, {"Tire1", "Tire2"}};
    memset(out, 0, 3 * 4 * sizeof(int));
    const int model = rider < 0 ? player_model(vehicle_id) : ai_model(vehicle_id);
    const row* m = model_row(model);
    if (!m) return;
    for (int a = 0; a < 3; a++)
        for (int k = 0; k < 2; k++) out[a][k] = integer(m, base[a][k], 50);
    for (int i = 0; rider < 0 && g_profile.open && i < g_profile.nbikes; i++)
        if (g_profile.bike[i].id == vehicle_id && g_profile.bike[i].tuned) {
            for (int a = 0; a < 3; a++)
                for (int k = 0; k < 2; k++) out[a][2 + k] = g_profile.bike[i].tune[2 * a + k];
            return;
        }
    const row* t = rider < 0 && !g_profile.open ? by("PlayerVehicleTuning", "PlayerVehicleId", vehicle_id) : NULL;
    if (t) {
        for (int a = 0; a < 3; a++)
            for (int k = 0; k < 2; k++) out[a][2 + k] = integer(t, tuned[a][k], 0);
        return;
    }
    int ids[32];
    part_stats(ids, events_vehicle_parts(rider, vehicle_id, ids, 32), out);
}
void events_model_stats(int model, int out[3][4]) {
    static const char* const base[3][2] = {{"DefaultEngine1", "DefaultEngine2"}, {"DefaultSuspension1", "DefaultSuspension2"}, {"DefaultTire1", "DefaultTire2"}};
    memset(out, 0, 3 * 4 * sizeof(int));
    const row* m = model_row(model);
    for (int a = 0; m && a < 3; a++)
        for (int k = 0; k < 2; k++) out[a][k] = integer(m, base[a][k], 50);
    int ids[64];
    part_stats(ids, events_model_parts(model, ids, 64), out);
}
int events_brand_icon(int model) {
    const row* sp = by("StoreProducts", "StoreProductId", integer(by("StoreAssets", "StoreAssetId", integer(model_row(model), "StoreAssetId", -1)), "StoreProductId", -1));
    const int brand = integer(sp, "BrandId", -1);
    return brand < 0 ? -1 : integer(by("Brand", "BrandId", brand), "BrandIconId", -1);
}
int events_last_vehicle(void) { return g_profile.open ? g_profile.last : integer(next("PlayerRider", NULL), "LastEquippedVehicle", 0); }
const char* events_hierarchy(int model) {
    if (!drawable(type_of_model(model))) return NULL;
    return text(by("VehicleHierarchies", "VehicleHierarchyId", integer(model_row(model), "VehicleHierarchyId", -1)), "AssetName");
}
static void package_of(int package_database, char* db, char* pkg) {
    db[0] = pkg[0] = 0;
    const row* pd = by("AssetPackageDatabase", "PackageDatabaseId", package_database);
    if (!pd) return;
    const char* d = text(by("AssetDatabase", "DatabaseId", integer(pd, "DatabaseId", -1)), "DatabaseName");
    const char* p = text(by("AssetPackage", "PackageId", integer(pd, "PackageId", -1)), "PackageName");
    if (!d || !p) return;
    snprintf(db, 64, "%s", d);
    snprintf(pkg, 64, "%s", p);
}
static int item(const char* table, const char* id_column, const char* type_column, int id, gar_item* out) {
    const row* r = by(table, id_column, id);
    if (!r) return 0;
    out->type = integer(r, type_column, -1);
    package_of(integer(r, "ModelPackageDatabaseId", -1), out->model_db, out->model_pkg);
    package_of(integer(r, "MaterialPackageDatabaseId", -1), out->mat_db, out->mat_pkg);
    return 1;
}
int events_part(int id, gar_item* out) { return item("VehiclePart", "VehiclePartId", "VehiclePartTypeId", id, out); }
int events_gear(int id, gar_item* out) { return item("RiderGear", "RiderGearId", "RiderGearTypeId", id, out); }
#include "events_profile.inc"
#include "events_career.inc"
