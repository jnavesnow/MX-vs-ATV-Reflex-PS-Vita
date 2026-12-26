/* The events the original's menus offer, from the game's own tables (MXTables_Default and the installed DLC tables), joined
 * as OpenReflex's FrontEndTables.cs / ReflexEvents.cs join them. */
#ifndef RXVIEW_EVENTS_H
#define RXVIEW_EVENTS_H

struct fmt_install;

typedef struct {
    int type_id, icon;
    char activity[24];
} ev_type;

typedef struct {
    int type_id, location_id, track_id, store_product, poster, preview, map, description;
    float sort;
    char level[64];
} ev_location;

typedef struct {
    int n, value[40];
    char type[16], singular[32], plural[32];
} ev_durations;

/* what the player chose: the fields of the core's event spec */
typedef struct {
    char activity[24], level[64], duration_type[16];
    int type_id, location_id, track_id, duration, vehicle_class;
    /* Vehicle Select: equip = 0 leaves the profile's own rider and bike; owner 0 the player's vehicle, 4 an AI rider's */
    int equip, vehicle_owner, vehicle_id, gear_set;
    int ai_skill; /* the setup page's AI choice: 0 none, 80..120; -1 not chosen there (the settings decide) */
    int series; /* MotoCareer: the series being raced, 0 for none (series ids raced here start above 0) */
    /* its format, which of its races this is, the rivals' vehicle class, and the first moto's points: ours, then the rivals' as the recording has them */
    int format, round, ai_class, points[12];
    char challenge[24]; int free_series; /* a Free Ride's challenge (the core's name of it, "" for the ride itself) and the Race And Ride series of its place */
    int riders, take, career; /* career: from Race And Ride, also when it is no series (Free Ride) */
} ev_choice;

/* ---- Vehicle Select ---- */
typedef struct { int id, gear_set; char name[48]; } gar_rider;   /* id -1: the player ("MY RIDES", no name) */
typedef struct { int id, locked; const char* key; } gar_type;    /* locked: the viewer cannot draw it */
typedef struct { int id, model; const char* key; } gar_vehicle;  /* key: the title's string key */
int events_riders(int type_id, gar_rider* out, int max);
int events_rider_types(int type_id, int rider, gar_type* out, int max);
int events_vehicles(int rider, int vehicle_type, gar_vehicle* out, int max);
/* engine / suspension / tires: base 1, base 2, bonus 1, bonus 2 (of 100) */
void events_stats(int rider, int vehicle_id, int out[3][4]);
int events_vehicle_parts(int rider, int vehicle_id, int* ids, int max);
int events_rider_gear(int rider, int gear_set, int* ids, int max);
int events_brand_icon(int vehicle_model);
int events_last_vehicle(void); int events_vehicle_model(int vehicle_id); int events_model_type(int model); /* the player's own */
const char* events_hierarchy(int vehicle_model);                 /* NULL: not a bike or ATV */
/* a vehicle part's or a gear's kind and packages ("" when it names none) */
typedef struct { int type; char model_db[64], model_pkg[64], mat_db[64], mat_pkg[64]; } gar_item;
int events_part(int id, gar_item* out);
int events_gear(int id, gar_item* out);

int events_load(struct fmt_install* in);
int events_model_of(int own, int vehicle);

/* ---- the player's profile (events_profile.inc): the game's own new player (PlayerRider and the Player* tables), then what
 * is bought and worn, saved as text at `path`. Until it is opened the game's tables stand. ---- */
void events_unlock(int everything); /* before events_profile (settings.txt): every vehicle stands in My Rides, all gear is owned, the whole career is open; nothing of it is written to the profile */
void events_profile(const char* path);
int events_balance(void); void events_card(int* number, int* percent); /* the Motocard: the rider's number (-1: none), and how much of the career is done */
/* the RiderGearType ids of the garage's Rider page in its order, with their string keys */
int events_gear_types(int* ids, const char** keys, int max);
/* one line of the shop: a single item, or (children) a product line that opens into its items */
typedef struct { int product, parent, asset, gear, children, owned, price; } gar_product;
/* parent -1: the type's lines and single items; else the items of that line. Unsorted: the menu sorts by title */
int events_gear_list(int type_id, int parent, gar_product* out, int max);
int events_gear_type(int gear);
int events_worn(int gear);
/* pays for and owns it; 0 when the balance is short */
int events_buy(int asset, int price);
void events_wear(int gear);
int events_product_icon(int product); /* its brand's picture, -1 */
/* MotoCareer: the series groups and a group's series, as their two pages show them; the race a series starts with; and the
 * core's profile snapshot taken back after it */
typedef struct {
    int id, product, icon, locked, placing, sort, fits; /* placing 0 first, 1, 2, else none; fits: the ridden vehicle is allowed */
    const char *key, *class_key;
    char format_key[48];
} gar_series;
typedef struct { int preview; const char* place_key; } gar_series_event;
/* the medals of a Free Ride series' challenges, in the page's order: 0 none, 1 bronze, 2 silver, 3 gold */
int events_medals(int series, int out[4]);
void events_medals_back(int fresh); /* career.bin, the profile as the last Free Ride left it; fresh: its money too */
int events_career_groups(gar_series* out, int max);
int events_career_series(int group, gar_series* out, int max);
enum { SERIES_SINGLE, SERIES_MOTO, SERIES_HEAT, SERIES_ELIMINATOR, SERIES_OVERTAKE, SERIES_OUTRUN, SERIES_FACEOFF, SERIES_SECTION, SERIES_RIVAL, SERIES_FREESTYLE }; enum { ROUND_FIRST, ROUND_LCQ, ROUND_LAST };
int events_career_choice(int series, ev_choice* out, gar_series_event* what); /* out NULL: only what it shows */
typedef struct { int place, prize, bonus, n; const char* key[8]; } ev_rewards; /* key: what has been unlocked */
int events_career_settle(int series, int place, ev_rewards* o); /* place from 0: its money, what it unlocks, the best place; 0 when there is no such series */
int events_model_product(int model);  /* a vehicle model's store product */
/* My Rides: the vehicle types in the garage's order, a type's models, buying one (with its standard parts) and riding it */
typedef struct { int model, id, locked, price, equipped; const char* key; } gar_bike; /* id -1: not owned */
int events_bike_types(int* ids, const char** keys, int max);
int events_shop_bikes(int type, gar_bike* out, int max);
int events_model_parts(int model, int* ids, int max); /* the standard ones */
void events_model_stats(int model, int out[3][4]); /* as events_stats, for one not owned */
int events_buy_bike(int model);
void events_ride(int vehicle_id);
/* what the garage sells for it, and its tuning; fitted, fit, tuning and tune are about the vehicle ridden last. A part is a gar_product's `gear` */
typedef struct { int type, tuning; char factory[24], key[48]; } gar_part_type; /* tuning: -1, or the first of its two in events_tuning's 8 */
int events_part_types(int model, gar_part_type* out, int max);
int events_part_list(int model, int type, int parent, gar_product* out, int max);
int events_part_tune(int part, int which);
int events_fitted(int part);
void events_fit(int part);
int events_tuning(int tune[8]); /* engine 1 2, suspension 1 2, tyres 1 2, braking, steering */
void events_tune(const int tune[8]);
/* the profile for rx_session_profile_import; 0 when there is none */
struct rx_profile_cell;
int events_profile_cells(struct rx_profile_cell* out, int max);
/* the seven types of the Event Select page, in its order */
const ev_type* events_types(int* n);
const ev_type* events_types_online(int* n); /* and the mini games after them */
int events_locations(int type_id, ev_location* out, int max);
const char* events_location_key(int location_id); /* the place's name, NULL when unknown */
/* the string key of a store product's title, and of a Localization id; NULL when unknown */
const char* events_title_key(int store_product);
const char* events_string_key(int localization_id);
/* Icon -> the database, package and asset of its picture */
int events_icon(int icon, const char** database, const char** package, const char** asset);
void events_durations(int type_id, ev_durations* out);
/* vehicle_type -1: the profile's. The vehicle classes of a type that include that vehicle, fewest types first: ids and name keys */
int events_classes(int type_id, int vehicle_type, int* ids, const char** keys, int max);
/* a choice for a type and location with the menus' defaults */
void events_default_choice(const ev_type* t, const ev_location* l, ev_choice* out);
/* "National/NAT_Concord" or "WaypointRace/FR_Alpine/1" (testing) */
int events_parse(const char* text, ev_choice* out);
#endif
