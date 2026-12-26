#define events_parse events_parse_listed
#include "../../shield-port/android/events.c"
#undef events_parse
int events_parse(const char* s, ev_choice* out) { /* Section Race is no arcade event: its own type and places */
    char level[64]; int track = 0; if (sscanf(s, "SectionRace/%63[^/]/%d", level, &track) < 1) return events_parse_listed(s, out);
    for (const row* r = next("EventType", NULL); r; r = next("EventType", r)) { const char* a = text(r, "ActivityName"); if (!a || strcmp(a, "SectionRace")) continue; ev_type t = {integer(r, "EventTypeId", -1), -1}; strcpy(t.activity, a);
        static ev_location l[64]; const int n = events_locations(t.type_id, l, 64); for (int k = 0; k < n; k++) if (!strcasecmp(l[k].level, level) && l[k].track_id == track) { events_default_choice(&t, &l[k], out); return 1; } } return 0;
}
/* every (owner, id) of a table: AI vehicles, new-player vehicles, shop models, gear sets, gear */
int all_of(const char* table, const char* column, int* out, int max) {
    int n = 0; for (const row* r = next(table, NULL); r; r = next(table, r)) { const int v = integer(r, column, -1); int i = 0; while (i < n && out[i] != v) i++; if (i == n && v >= 0 && n < max) out[n++] = v; } return n;
}
int model_of_ai(int v) { return ai_model(v); }
int model_of_player(int v) { for (const row* r = next("PlayerVehicle", NULL); r; r = next("PlayerVehicle", r)) if (integer(r, "PlayerVehicleId", -1) == v) return integer(r, "VehicleModelId", -1); return -1; }
const char* rider_name(int id) { const row* r = by("AIRider", "AIRiderId", id); const char* n = r ? text(r, "DisplayName") : NULL; return n ? n : ""; }
/* the parts a model can wear: its standard ones and all the garage sells (GarageVehicleCustomize:BuildStoreList) */
int parts_of(int model, int* ids, int* types, int max) {
    int n = 0; for (const row* r = next("VehicleModelParts", NULL); r; r = next("VehicleModelParts", r)) { if (integer(r, "VehicleModelId", -1) != model) continue; const int id = integer(r, "VehiclePartId", -1); int i = 0; while (i < n && ids[i] != id) i++; if (i < n || n >= max) continue;
        const row* sp = by("StoreProducts", "StoreProductId", integer(by("StoreAssets", "StoreAssetId", integer(r, "StoreAssetId", -1)), "StoreProductId", -1)); if (!integer(r, "Default", 0) && (!sp || integer(sp, "Hidden", 0))) continue;
        ids[n] = id; types[n++] = integer(by("VehiclePart", "VehiclePartId", id), "VehiclePartTypeId", -1); } return n;
}
