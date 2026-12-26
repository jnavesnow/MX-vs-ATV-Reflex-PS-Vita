#include <time.h>
/* ---- MotoCareer (RaceAndRide.lua, RaceAndRideEvents.lua): the Tour series by group. The rules of a race, its points,
 * winnings and unlocks are the core's own (career.inc drives it); this is what the two pages show, and what is taken back
 * from the core's profile afterwards. ---- */
#define CHALLENGES_PRODUCT 2904 /* Free Ride */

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
        if (!is_tour(r) || group < 0 || (product_column(group, "Hidden") == 1 && !unlocked(group))) continue; /* RaceAndRide.lua: a hidden one shows once it is open */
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

static int class_has(int vclass, int type, int* size) {
    int has = 0;
    *size = 0;
    for (const row* t = next("VehicleClassType", NULL); t; t = next("VehicleClassType", t))
        if (integer(t, "VehicleClassId", -1) == vclass) { ++*size; has |= integer(t, "VehicleTypeId", -1) == type; }
    return has;
}
/* the rules of a series' race (Series, SeriesEventRules). Its rivals ride: Fixed, the series' class; Matched, the player's own type: the smallest class
 * that has it; Rival, the other types of the series' class (career_progress.c: rx_career_vehicle_class_for_types: most of the wanted types, then the smallest class) */
static int career_rules(const row* r, int id, int type, ev_choice* out) {
    const char *format = text(r, "SeriesFormat"), *ai = text(r, "SeriesAIFormat");
    const row* rules = by("SeriesEventRules", "SeriesId", id);
    if (!format || !ai || !rules) return 0;
    if (!strcmp(format, "SingleEvent")) out->format = SERIES_SINGLE;
    else if (!strcmp(format, "Moto")) out->format = SERIES_MOTO;
    else if (!strcmp(format, "Heat")) out->format = SERIES_HEAT;
    else if (!strcmp(format, "Eliminator")) out->format = SERIES_ELIMINATOR;
    else if (!strcmp(format, "Overtake")) out->format = SERIES_OVERTAKE;
    else if (!strcmp(format, "Outrun")) out->format = SERIES_OUTRUN;
    else if (!strcmp(format, "Faceoff")) out->format = SERIES_FACEOFF;
    else if (!strcmp(format, "SectionRace")) out->format = SERIES_SECTION;
    else return 0;
    if (!strcmp(ai, "Rival") && out->format == SERIES_SINGLE) out->format = SERIES_RIVAL;
    if (!strcmp(out->activity, "Freestyle")) out->format = SERIES_FREESTYLE;
    const int mine = type_of_model(player_model(events_last_vehicle()));
    int ids[8], size, least = 1000;
    const char* keys[8];
    if (events_classes(type, mine, ids, keys, 8)) out->vehicle_class = ids[0];
    out->duration = out->format == SERIES_HEAT ? 3 : integer(rules, "Duration", 1);
    out->riders = integer(rules, "NumRiders", 12);
    if (out->format == SERIES_ELIMINATOR) out->duration = out->riders - 1;
    if (out->format == SERIES_SECTION) snprintf(out->duration_type, sizeof out->duration_type, "Minutes");
    out->take = (int)(time(NULL) % 3);
    out->ai_skill = 95; /* the game's own normal */
    if (!strcmp(ai, "Fixed")) out->ai_class = integer(r, "VehicleClassId", -1);
    else if (!strcmp(ai, "Matched")) {
        out->ai_class = -1;
        for (const row* c = next("VehicleClass", NULL); c; c = next("VehicleClass", c)) {
            const int k = integer(c, "VehicleClassId", -1);
            if (k >= 0 && class_has(k, mine, &size) && (size < least || (size == least && k < out->ai_class))) out->ai_class = k, least = size;
        }
    } else if (!strcmp(ai, "Rival")) {
        const int whole = integer(r, "VehicleClassId", -1);
        int most = 0;
        out->ai_class = -1;
        for (const row* c = next("VehicleClass", NULL); c; c = next("VehicleClass", c)) {
            const int k = integer(c, "VehicleClassId", -1);
            int n = 0;
            class_has(k, -1000, &size); /* its size */
            for (const row* t = next("VehicleClassType", NULL); k >= 0 && t; t = next("VehicleClassType", t)) {
                const int v = integer(t, "VehicleTypeId", -1);
                int unused;
                n += integer(t, "VehicleClassId", -1) == k && v != mine && class_has(whole, v, &unused);
            }
            if (n && (n > most || (n == most && (size < least || (size == least && k < out->ai_class))))) most = n, least = size, out->ai_class = k;
        }
    } else return 0;
    return out->ai_class >= 0;
}
/* a series is over (career_rewards.c: 005b1530, 005b20b0): the place's prize always; a better place than ever, of the first three, also its bonus,
 * the products the series unlocks and the event's own */
static void reward(int product, ev_rewards* o) {
    if (product < 0) return;
    for (int i = 0; i < g_profile.nunlocked; i++) if (g_profile.unlocked[i] == product) return;
    unlock(product);
    const char* key = events_title_key(product);
    if (key && o->n < 8) o->key[o->n++] = key;
}
int events_career_settle(int id, int place, ev_rewards* o) {
    const row* r = by("Series", "SeriesId", id);
    memset(o, 0, sizeof *o);
    o->place = place;
    if (!g_profile.open || !r || place < 0) return 0;
    int k = 0;
    while (k < g_profile.nseries && g_profile.series[k].id != id) k++;
    if (k == 128) return 0;
    if (k == g_profile.nseries) { g_profile.series[k].id = id; g_profile.series[k].best = 1000; g_profile.nseries++; }
    const int better = place < g_profile.series[k].best && place < 3, points = integer(r, "SeriesPointId", -1);
    for (const row* p = next("SeriesPoints", NULL); p; p = next("SeriesPoints", p))
        if (integer(p, "SeriesPointId", -2) == points && integer(p, "Place", -1) == place + 1) {
            o->prize = integer(p, "Reward", 0);
            o->bonus = better ? integer(p, "BonusReward", 0) : 0;
            break;
        }
    if (better) {
        for (const row* u = next("SeriesRewardsUnlock", NULL); u; u = next("SeriesRewardsUnlock", u))
            if (integer(u, "SeriesId", -1) == id) reward(integer(u, "StoreProductId", -1), o);
        static ev_location l[96];
        const row* at = by("SeriesEventLocations", "SeriesId", id);
        const int n = events_locations(integer(r, "EventTypeId", -1), l, 96);
        for (int i = 0; at && i < n; i++)
            if (l[i].location_id == integer(at, "EventLocationId", -1) && l[i].track_id == integer(at, "TrackId", 0)) reward(l[i].store_product, o);
    }
    if (place < g_profile.series[k].best) g_profile.series[k].best = place;
    g_profile.balance += o->prize + o->bonus;
    profile_save();
    return 1;
}

/* the series' first event as an event choice; 0 when this viewer cannot run it yet */
int events_career_choice(int id, ev_choice* out, gar_series_event* what) {
    const row* r = by("Series", "SeriesId", id);
    const row* at = by("SeriesEventLocations", "SeriesId", id);
    const int type = integer(r, "EventTypeId", -1), location = integer(at, "EventLocationId", -1);
    int track = integer(at, "TrackId", 0);
    if (track < 0) track = 0;
    const char* format = text(r, "SeriesFormat");
    /* Section Race has an event type of its own, which the arcade does not list */
    ev_type section = {0};
    section.type_id = type;
    snprintf(section.activity, sizeof section.activity, "SectionRace");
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
            out->career = 1;
            if (!strcmp(t->activity, "FreeRide")) { out->ai_skill = 0; out->free_series = id; return 1; } /* no series: an ordinary Free Ride (RaceAndRideChallenges.lua: DisableSeriesMode) */
            out->series = id;
            return career_rules(r, id, type, out);
        }
    }
    return 0;
}

/* the test switch: the first vehicle there is that the series allows, when the one ridden is not */
static void career_fit(int id) {
    int size; const int whole = integer(by("Series", "SeriesId", id), "VehicleClassId", -1);
    if (class_has(whole, type_of_model(player_model(events_last_vehicle())), &size)) return;
    for (int i = 0, n = player_vehicles(); i < n; i++) { int v, model; player_vehicle(i, &v, &model); if (class_has(whole, type_of_model(model), &size)) { g_profile.last = v; return; } }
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
static void career_path(char* out, size_t n) {
    const char* slash = strrchr(g_profile.path, '/');
    snprintf(out, n, "%.*s/career.bin", slash ? (int)(slash - g_profile.path) : 1, slash ? g_profile.path : ".");
}
static struct { int place, medal; } g_medal[64]; static int g_nmedals; /* place: EventTypeLocationId */
void events_medals_back(int fresh) {
    char path[560];
    career_path(path, sizeof path);
    FILE* f = g_profile.open ? fopen(path, "rb") : NULL;
    if (!f) return;
    fseek(f, 0, SEEK_END);
    const long bytes = ftell(f);
    rewind(f);
    void* data = bytes > 0 ? malloc((size_t)bytes) : NULL;
    const int got = data && fread(data, 1, (size_t)bytes, f) == (size_t)bytes;
    fclose(f);
    const rx_player_snapshot_header* h = data;
    if (!got || (size_t)bytes < sizeof *h || h->magic != RX_PLAYER_SNAPSHOT_MAGIC || h->total_bytes > (size_t)bytes) { free(data); return; }
    snapshot s;
    s.tables = h->tables;
    s.table = (const void*)(h + 1);
    s.columns = (const void*)(s.table + h->tables);
    s.cells = (const void*)(s.columns + h->columns);
    const rx_player_snapshot_table* t;
    if ((const char*)(s.cells + h->cells) <= (const char*)data + bytes) {
        if (fresh && snap_rows(&s, "PlayerRider", &t)) g_profile.balance = snap_value(&s, t, 0, "AccountBalance", g_profile.balance);
        for (int i = 0, n = snap_rows(&s, "PlayerChallenges", &t); i < n && g_nmedals < 64; i++) {
            g_medal[g_nmedals].place = snap_value(&s, t, i, "EventTypeLocationId", -1);
            g_medal[g_nmedals++].medal = snap_value(&s, t, i, "Gold", 0) > 0 ? 3 : snap_value(&s, t, i, "Silver", 0) > 0 ? 2 : snap_value(&s, t, i, "Bronze", 0) > 0 ? 1 : 0;
        }
        for (int i = 0, n = snap_rows(&s, "PlayerSeriesStatus", &t); i < n; i++) { /* a place with all its golds */
            const int id = snap_value(&s, t, i, "SeriesId", -1), best = snap_value(&s, t, i, "BestPlaceFinish", 1000);
            int k = 0;
            while (k < g_profile.nseries && g_profile.series[k].id != id) k++;
            if (best >= 3 || k == 128) continue;
            if (k == g_profile.nseries) g_profile.nseries++, g_profile.series[k].best = best;
            g_profile.series[k].id = id;
            if (best < g_profile.series[k].best) g_profile.series[k].best = best;
        }
        if (fresh) profile_save();
    }
    say("medals: %d challenges ridden, %d credits", g_nmedals, g_profile.balance);
    free(data);
}
int events_medals(int series, int out[4]) {
    const int location = integer(by("SeriesEventLocations", "SeriesId", series), "EventLocationId", -1);
    int n = 0;
    for (const row* r = next("EventTypeLocations", NULL); r && n < 4; r = next("EventTypeLocations", r)) {
        const int type = integer(r, "EventTypeId", -1);
        if (integer(r, "EventLocationId", -2) != location || type == 9 || integer(by("EventType", "EventTypeId", type), "IsChallenge", 0) != 1) continue;
        out[n] = 0;
        for (int i = 0; i < g_nmedals; i++) if (g_medal[i].place == integer(r, "EventTypeLocationId", -1)) out[n] = g_medal[i].medal;
        n++;
    }
    return n;
}
/* App.CalculateCareerCompletion (00743870): each series by its weight, a third of it for a third place, two for a second */
void events_card(int* number_out, int* percent) {
    float weighted = 0, total = 0;
    for (const row* r = next("Series", NULL); r; r = next("Series", r)) {
        const float factor = number(r, "CareerCompletionFactor", 0); total = factor + total; const int id = integer(r, "SeriesId", -1); int best = -1;
        for (int i = 0; i < g_profile.nseries; i++) if (g_profile.series[i].id == id) { best = g_profile.series[i].best; break; }
        if ((unsigned)best > 2u) continue; float w = (float)(3 - best); w = w * 0.33333334f; w = w * factor; weighted = w + weighted;
    }
    *percent = total == 0 ? 0 : (int)floor((double)(weighted / total) * 100.0); *number_out = integer(next("PlayerRider", NULL), "Number", -1);
}
