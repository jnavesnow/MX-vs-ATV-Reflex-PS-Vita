/* Picture settings, one place for the menus to come. A mode sets every value; single values can then be overridden in
 * settings.txt beside the game files:
 *     mode=performance            (the default) or mode=original (the game's own distances, nothing cut)
 *     small_object_distance=0.6   share of the game's draw distance for small scenery
 *     detail_distance=0.6         share of the distance at which scenery drops to its lower-detail model
 *     stitch_ground=0             leave the hairline gaps between ground blocks (a few triangles fewer)
 *     sky=1 people=1 extras=1     sky dome, crowds and staff, the event's own objects (all off in performance mode; people off in both)
 *     water=1                     rivers and lakes, without waves (on by default on the Mac only)
 *     bike_shadow=1 dirt=1        shade under the bike; dirt spray (dirt is off by default on the SHIELD)
 *     crew_chiefs=1               the crew at the winner's mound (off in performance mode)
 *     ai_riders=11                computer riders against you, 0..11 (the original's field is 12). SPECIAL SHIELD NOTE: likely the
 *                                 heaviest thing here, 0 there until measured (SHIELD_COSTS.md)
 *     ai_skill=95                 their difficulty, 0..120 (95 = the original's normal) */
typedef struct {
    const char* mode;
    float small_object_distance, detail_distance;
    float frame_lead_ms; /* how long before its screen refresh a picture is started: longer is steadier, shorter answers sooner */
    float present_ms;    /* the time given with a picture, after its refresh time: moves where it falls between refreshes */
    int priority;        /* 1: the game and drawing threads ask to go ahead of background work */
    int frame_log;       /* 1: a log line for every picture */
    int crew_chiefs;     /* 1: the crew at the winner's mound (13 more figures there) */
    int stitch_ground;   /* 1: ground blocks of different detail meet without gaps */
    int sharp_ground;    /* 1: the ground filtered for shallow angles (anisotropic, between mip levels) */
    int sky;             /* 1: the level's sky dome instead of a flat colour */
    int people;          /* 1: crowds, staff and flags */
    int water;           /* 1: the level's still water (not yet measured on the SHIELD: off there) */
    int extras;          /* 1: the objects of the event's own part of the level (Free Ride's markers, hovercraft ...) */
    int bike_shadow;     /* 1: a soft patch of shade on the ground under the bike */
    int dirt;            /* 1: a simple spray of dirt off the rear wheel (off on the SHIELD until measured there) */
    int screens;         /* stadium video screens: 0 off, 1 a still picture, 2 moving (still on the SHIELD until measured) */
    int tonemap;         /* 1: each level's brightness as the original's tone mapping sets it */
    int forest;          /* the level's trees: 0 none, 1 within 700 m, 2 all, 3 all with the near ones in 3D */
    int lot;             /* ride the practice lot while the event loads */
    int ai_riders;       /* computer riders, 0..11 */
    int ai_skill;        /* their difficulty, 0..120 */
    int ghost_contact;   /* 1: recorded riders can be bumped and knocked down, and can do the same to you */
    int fast_ai;         /* "Fast AI": computer riders played back from recordings instead of simulated (fastai.inc); on for the SHIELD */
    float render_scale;  /* Android: the picture drawn at this fraction of the screen's size and scaled up by the display; 1 = full, the default */
    int max_steps;       /* the most physics steps a late picture may catch up with, 2..4; 4 (the default) keeps the race in real time.
                          * 2: a slow spot is over sooner, but the game runs slow while it lasts (the steps themselves are the same) */
    int inspect;       /* 0 off; 1: one line a picture saying where its time went (android/inspect.py names the causes);
                          * 2: also waits for the graphics chip before showing the picture, to time it (this slows the run) */
    int model_lod;     /* 1: far computer riders and bikes use the game's own simpler models, at its own distances; 0 (default): full */
    int trim;          /* stages of a racing step left out: 1 render sync, 4 scene ticker (kept when people are shown); 0 (default): none, 5: both */
} settings;
extern settings g_settings;
void settings_load(const char* path);
