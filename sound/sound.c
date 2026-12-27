/* What sounds when: surfaces, landings, collisions, the rider, the crowd, the ambience, the announcer, the songs and the menus.
 * After OpenReflex's OriginalGameSound.cs, OriginalLevelSound.cs and OriginalMusic.cs, whose rules and numbers are the original's (MXRegistry.xml, VehicleFoleyAudioParameters). */
#include "sound.h"
#include "race.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include "rx_podium_api.h"
#ifdef __vita__
#include <psp2/kernel/threadmgr.h>
#endif
#include "../ui/sfx.h"
#define MPH 0.68182f
static float g_ms; static snd_common* C; static char g_dir[128]; static sound_settings S; int sound_events_played; static int g_random_start;
static void start(ev* e, ev_ref r, const float at[3]) { if (!r.e) return; ev_play(e, r, at); sound_events_played++;
#ifndef __vita__
    if (getenv("STARTS")) printf("start %s at %.2f\n", r.e->path, g_ms / 1000);
#endif
}
static float unit(float v) { return v >= 1 ? 1 : v > 0 ? v : 0; }
static float far2(const float a[3], const float b[3]) { const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2]; return x * x + y * y + z * z; }
/* ---- the menus' sounds: asked for from the drawing thread, played by the game's ---- */
static ev g_ui_ev[8]; static ev_ref g_ui_ref[64]; static volatile uint8_t g_asked[16]; static volatile unsigned g_asked_n; static unsigned g_answered;
void sfx_ui(const char* name) { if (!C) return; for (uint32_t i = 0; i < C->uis; i++) if (!strcmp(C->ui[i].name, name)) { g_asked[g_asked_n & 15] = i; __atomic_store_n(&g_asked_n, g_asked_n + 1, __ATOMIC_RELEASE); return; } }
static void ui_sounds(void) { const unsigned n = __atomic_load_n(&g_asked_n, __ATOMIC_ACQUIRE); if (n - g_answered > 8) g_answered = n - 8; for (; g_answered != n; g_answered++) { int k = 0; while (k < 7 && g_ui_ev[k].playing) k++; start(&g_ui_ev[k], g_ui_ref[g_asked[g_answered & 15]], NULL); } }
static int wanted_ui(const char* path) { for (uint32_t i = 0; i < C->uis; i++) if (!strcmp(C->ui[i].path, path)) return 1; return 0; }
static snd_bank* bank(const char* file, int (*wanted)(const char*)) { char p[256]; if (!*file) return NULL; snprintf(p, sizeof p, "%s%s", g_dir, file); return ev_load(p, wanted); }
static int g_music_again;
void sound_volumes(const sound_settings* s) {
    if (S.on && S.music <= 0 && s->music > 0) g_music_again = 1; const int on = S.on; S = *s; S.on = on;
    mus_volume(s->music / 100.0f); ev_volume[CH_ENGINE] = s->engine / 100.0f; ev_volume[CH_EFFECTS] = ev_volume[CH_DRIVEON] = ev_volume[CH_SKID] = ev_volume[CH_SCENARIO] = ev_volume[CH_VOICE] = s->effects / 100.0f;
    ev_volume[CH_CROWD] = s->crowd ? s->effects / 100.0f : 0; ev_volume[CH_UI] = s->menu / 100.0f;
}
int sound_open(const char* dir, const sound_settings* s) {
    if (!s->on || C) return C != NULL; S = *s; snprintf(g_dir, sizeof g_dir, "%s", dir); char p[256]; snprintf(p, sizeof p, "%scommon.dat", dir); FILE* f = fopen(p, "rb"); if (!f) return 0; snd_common* c = malloc(sizeof *c); const int ok = c && fread(c, sizeof *c, 1, f) == 1 && c->magic == SND_COMMON; fclose(f); if (!ok) { free(c); return 0; }
    sound_volumes(s);
    C = c; g_random_start = (int)time(NULL); bank("UI_02.snd", wanted_ui); for (uint32_t i = 0; i < c->uis; i++) g_ui_ref[i] = ev_find(c->ui[i].path);
#ifdef __vita__
    if (!snd_start()) { C = NULL; return 0; }
#endif
    return 1;
}
void sfx_load(struct fmt_install* in, const char* d) {}
static void song(const snd_track* t, float fade, int loop) { if (S.music <= 0) return; char p[256]; snprintf(p, sizeof p, "%smusic/%s.adp", g_dir, t->bank); mus_play(p, t->volume, fade, loop); }
static int g_theme_on;
static void theme(float fade) { if (!C || !C->themes || (g_theme_on && mus_playing())) return; g_theme_on = 1; song(&C->theme[(unsigned)g_random_start % C->themes], fade, 1); }
void sound_first(void) { theme(0.3f); } /* with the picture the program starts with */
void sfx_menu_music(int on) { if (!C) return; if (on && C->themes) theme(2.5f); else g_theme_on = 0, mus_stop(0.3f); }
const char* sfx_race_music(int on) { return NULL; }
void sfx_duck(int on) {}
void sound_pause(int on) { if (!C || ev_held == on) return; ev_held = on; snd_hold(on); mus_duck(on ? 0.5f : 1, 0.5f); }
void sound_idle(float dt) { if (!C) return; ui_sounds(); ev_tick(dt); }
void sound_close(void) {
    static int closed; if (!C || closed++) return; mus_stop(0.25f); snd_hold(1);
#ifdef __vita__
    sceKernelDelayThread(330000);
#endif
}
/* ---- the track ---- */
typedef struct { ev_ref drive, skid, landing, foley[3], tire[3]; } surface_refs;
static snd_level* L; static snd_emitter* g_em; static float (*g_pt)[3]; static surface_refs g_surface[16]; static ev_ref g_name[SND_COLLISIONS], g_water;
static ev_ref g_wind, g_land[2], g_chain, g_vocal[6], g_crowd_ref[4], *g_em_ref; static int g_crowd = -1, g_engine_size = -1; static char g_format[24];
static int wanted_level(const char* path) {
    if (strncmp(path, "scenarios", 9) == 0) return 1; for (uint32_t i = 0; i < L->emitters; i++) if (!strcmp(g_em[i].path, path)) return 1; if (!strcmp(L->water, path)) return 1; for (int i = 0; i < SND_COLLISIONS; i++) if (!strcmp(L->collision[i], path)) return 1;
    for (int i = 0; i < 16; i++) { const snd_surface* s = &L->surface[i]; if (!strcmp(s->drive, path) || !strcmp(s->skid, path) || !strcmp(s->landing, path)) return 1; for (int k = 0; k < 3; k++) if (!strcmp(s->foley[k], path) || !strcmp(s->tire_event[k], path)) return 1; } return 0;
}
static int wanted_foley(const char* p) { return strstr(p, "/wind_on_speed") || strstr(p, "/landing") || strstr(p, "/chain_slap"); }
static void crowd_open(int type) { if (g_crowd >= 0 || type < 0 || type > 1 || !S.crowd) return; g_crowd = type; bank(type ? "CROWD_OUT_LRG.snd" : "CROWD_IND_LRG.snd", NULL); static const char* const n[4] = {"amb", "rct_neg", "rct_pos", "rct_pos_start_end"}; for (int i = 0; i < 4; i++) { char p[128]; snprintf(p, sizeof p, "%s/crowd_%s", C->crowd[type], n[i]); g_crowd_ref[i] = ev_find(p); } }
static int first_person(struct rx_session* s) { return rx_session_first_person_view(s); }
static const core_calls OWN = {rx_session_vehicle_audio, rx_session_sound, rx_session_vehicle_audio_finished, first_person}; const core_calls* snd_core = &OWN;
static rx_vehicle_audio_state g_va; static rx_sound_state g_st;
static const rx_vehicle_audio_rider* local(struct rx_session* s) { g_va.size = sizeof g_va; g_va.version = RX_VEHICLE_AUDIO_VERSION; if (snd_core->vehicle_audio(s, &g_va) || !g_va.valid) return NULL; for (int i = 0; i < g_va.rider_count && i < RX_VEHICLE_AUDIO_RIDERS; i++) if ((g_va.riders[i].flags & (RX_VA_VALID | RX_VA_LOCAL_HUMAN)) == (RX_VA_VALID | RX_VA_LOCAL_HUMAN)) return &g_va.riders[i]; return NULL; }
static int state(struct rx_session* s) { g_st.size = sizeof g_st; g_st.version = RX_SOUND_VERSION; return !snd_core->sound(s, &g_st) && g_st.valid; }
static void engine_load(int size) { if (g_engine_size >= 0 || size < 0 || size >= SND_SIZES) return; g_engine_size = size; printf("engine size %d, %s\n", size, C->engine_file[size]); bank(C->engine_file[size], NULL); engine_open(C, size); }
static int g_lot; static void* g_kept; static void lot_forget(void);
void sound_race_open(struct rx_session* s, const char* level, const char* activity) {
    if (!C) return; if (g_lot == 2) lot_forget(); char p[256]; snprintf(p, sizeof p, "%s%s.lvl", g_dir, level); FILE* f = fopen(p, "rb"); L = calloc(1, sizeof *L); if (!L) { if (f) fclose(f); return; }
    if (f && (fread(L, sizeof *L, 1, f) != 1 || L->magic != SND_LEVEL)) memset(L, 0, sizeof *L);
    g_em = calloc(L->emitters + 1, sizeof *g_em); g_em_ref = calloc(L->emitters + 1, sizeof *g_em_ref); g_pt = calloc(L->points + 1, 12); if (!g_em || !g_em_ref || !g_pt || (f && (fread(g_em, sizeof *g_em, L->emitters, f) != L->emitters || fread(g_pt, 12, L->points, f) != L->points))) L->emitters = 0; if (f) fclose(f);
    /* those of the ride stay from the lot to the race, the level's own come after them and go with it */
    static int shared; if (!shared++) { bank("VEHICLE_FOLEY_01.snd", wanted_foley); bank("RIDER_AUDIO.snd", NULL); } if (g_lot) { const rx_vehicle_audio_rider* r = local(s); if (r) engine_load(r->engine_size); g_kept = ev_mark(); }
    for (uint32_t i = 0; i < L->projects; i++) bank(L->project[i], wanted_level);
    static const char* const act[][3] = {{"National", "NATIONALS", "NATIONAL"}, {"Supercross", "SUPERCROSS", "SUPERCROSS"}, {"WaypointRace", "WAYPOINT", "WAYPOINTRACE"}, {"FreeRide", "FREERIDE", "FREERIDE"}, {"Terracross", "TERRACROSS", "TERRACROSS"}, {"Powercross", "POWERCROSS", "POWERCROSS"}, {"Freestyle", "FREESTYLE", "FREESTYLE"}, {"Tag", "", "TAG"}, {"Snake", "", "SNAKE"}, {"Infection", "", "OUTBREAK"}};
    if (!g_lot) for (int i = 0; i < 10; i++) if (!strcmp(act[i][0], activity)) { if (act[i][1][0]) snprintf(p, sizeof p, "ACTIVITY_%s.snd", act[i][1]), bank(p, NULL); snprintf(p, sizeof p, "%s_ENG.snd", act[i][2]); bank(p, NULL); snprintf(g_format, sizeof g_format, "%s", act[i][2]); }
    for (uint32_t i = 0; i < L->emitters; i++) g_em_ref[i] = ev_find(g_em[i].path); for (int i = 0; i < SND_COLLISIONS; i++) g_name[i] = ev_find(L->collision[i]); g_water = ev_find(L->water);
    for (int i = 0; i < 16; i++) { const snd_surface* u = &L->surface[i]; surface_refs* r = &g_surface[i]; r->drive = ev_find(u->drive); r->skid = ev_find(u->skid); r->landing = ev_find(u->landing); for (int k = 0; k < 3; k++) r->foley[k] = ev_find(u->foley[k]), r->tire[k] = ev_find(u->tire_event[k]); }
    g_wind = ev_find("vehicle_foley_01/shared_foley/wind_on_speed"); g_chain = ev_find("vehicle_foley_01/bike_foley/chain_slap"); g_vocal[0] = ev_find("rider_audio/fx/wreck_avoidance_warn"); g_vocal[1] = ev_find("rider_audio/fx/wreck_avoidance_success"); g_vocal[3] = ev_find("rider_audio/vocal/rider_grunt"); g_vocal[4] = ev_find("rider_audio/vocal/rider_yell");
    const rx_vehicle_audio_rider* r = local(s); if (r) engine_load(r->engine_size); if (state(s) && !g_lot) crowd_open(g_st.crowd.type);
}
void sound_lot_open(struct rx_session* s, const void* core) { if (!C) return; snd_core = core; g_lot = 1; sound_race_open(s, "UI_Compound", "FreeRide"); g_lot = 2; }
/* ---- the local rider ---- */
static struct {
    int have; rx_sound_rider s, prev; int airborne, landed[4]; float water, in_air[4], last_air[4]; struct { int on; float age, peak; } touch[2][4]; float clank[2]; ev land[2][2]; int side[2]; ev chain, wind, vocal[6]; int flag[6];
    int cur, now; ev water_ev; struct { ev drive, skid, landing, foley[3], tire[3]; } on[2]; /* a new surface takes the other set: the last one's fade out */
} R = {.cur = -1, .clank = {-1e9f, -1e9f}};
static const rx_vehicle_audio_rider* V; static const float* g_pelvis;
static float ratio(snd_trig t, float v) { if (!t.on) return 0; float x = (v - t.value) / fabsf(t.width); if (t.neg) x = 1 - x; return x != x ? 0 : unit(x); }
static int same(snd_trig t, int v) { return t.neg ? v != (t.value != 0) : v == (t.value != 0); }
static int over(snd_trig t, float x, float* v) { if (!t.on) return 1; if (t.neg ? x >= t.value : x < t.value) return 0; const float q = ratio(t, x); if (q > *v) *v = q; return 1; }
static float tire_value(const snd_tire* t, const rx_sound_wheel* w, int landed) {
    if (!t->on || (t->in_air.on && !same(t->in_air, w->flags & RX_SW_AIR ? 1 : 0)) || (t->landed.on && !same(t->landed, landed)) || (t->in_water.on && !same(t->in_water, w->flags & RX_SW_WATER ? 1 : 0)) || (t->hit_water.on && !same(t->hit_water, w->flags & RX_SW_WATER_ENTERED ? 1 : 0))) return 0;
    float v = 0; return over(t->side, w->side_slip2, &v) && over(t->roll, w->roll_slip2, &v) && over(t->susp, w->suspension_force, &v) && over(t->ang, w->angular_velocity, &v) && over(t->depth, w->depth, &v) ? v : 0;
}
/* on: going, with this value of its parameter; else ended */
static void keep(ev* e, ev_ref r, int on, const char* name, float v) { if (!on || !r.e) { ev_stop(e); return; } ev_move(e, V->position); if (!e->playing || e->ref.e != r.e || e->keyed || e->stopping) start(e, r, V->position); if (name) ev_param(e, name, v); else ev_first_param(e, v); }
#define O R.on[R.now]
static void surface_stop(void) { ev_stop(&O.drive); ev_stop(&O.skid); ev_stop(&O.landing); for (int k = 0; k < 3; k++) ev_stop(&O.foley[k]), ev_stop(&O.tire[k]); }
static void drive_on(void) {
    const int n = V->vehicle_kind ? 4 : 2; int zone = -1, id = -1, all = 1; float best = 1e30f;
    for (int g = 0; g < n; g++) { const rx_sound_wheel* w = &R.s.wheels[g]; if (!(w->flags & RX_SW_WATER)) all = 0; if (w->flags & RX_SW_AIR) continue; const float d = far2(w->position, ev_ears); if (d < best) best = d, zone = w->zone, id = w->contact_id; }
    const int s = id != -1 ? id + 8 : zone; if (s != R.cur) { surface_stop(); R.now ^= 1; } R.cur = s; if (s < 0 || s > 15) return; const snd_surface* u = &L->surface[s]; const surface_refs* r = &g_surface[s]; if (!*u->drive || (s < 8 && !*u->skid)) return;
    const snd_size* z = &L->size[V->engine_size < 0 ? 0 : V->engine_size >= SND_SIZES ? SND_SIZES - 1 : V->engine_size]; float skid = 0, land = 0, depth = 0, ft[3] = {0};
    for (int g = n - 1; g >= 0; g--) { const rx_sound_wheel* w = &R.s.wheels[g]; if (R.landed[g] && w->suspension_force >= z->susp.value) land = fmaxf(land, ratio(z->susp, w->suspension_force)); if (*L->water && w->flags & RX_SW_WATER) depth = fmaxf(depth, w->depth);
        const float a = w->side_slip2 >= z->side.value ? ratio(z->side, w->side_slip2) : 0, b = w->roll_slip2 >= z->roll.value ? ratio(z->roll, w->roll_slip2) : 0; if (!(w->flags & RX_SW_AIR)) skid = fmaxf(skid, fmaxf(a, b));
        for (int k = 0; k < 3; k++) ft[k] = fmaxf(ft[k], u->use_land[k] ? 0 : u->use_skid[k] ? fmaxf(a, b) : tire_value(&u->tire[k], w, R.landed[g])); }
    const float mph = V->speed * MPH; keep(&O.drive, r->drive, !all, "mph", mph); keep(&O.skid, r->skid, skid > 0 && !all, "skidfactor", skid); keep(&O.landing, r->landing, land > 0 && !all, "skidfactor", land); keep(&R.water_ev, g_water, depth > 0, "mph", mph); ev_param(&R.water_ev, "depth", depth);
    for (int k = 0; k < 3; k++) keep(&O.foley[k], r->foley[k], !all, "mph", mph), keep(&O.tire[k], r->tire[k], ft[k] > 0 && !all, NULL, ft[k]);
}
/* a touch-down counts after 0.15 s in the air; the force of its first 0.05 s says how loud (OpenReflex's judging of the original's trigger, which rang at every bump) */
static void landing(int k, ev_ref r, float least, float dt) {
    if (!r.e) return; const int n = V->vehicle_class == RX_VA_CLASS_MX ? 1 : R.s.wheel_count; float best = -1;
    for (int g = 0; g < n && g < 4; g++) { const rx_sound_wheel* w = &R.s.wheels[g]; const int air = (w->flags & RX_SW_AIR) != 0;
        if (R.landed[g] && R.last_air[g] >= 0.15f && !R.touch[k][g].on) R.touch[k][g].on = 1, R.touch[k][g].age = 0, R.touch[k][g].peak = w->suspension_force; else if (R.touch[k][g].on) { if (air) R.touch[k][g].on = 0; else R.touch[k][g].peak = fmaxf(R.touch[k][g].peak, w->suspension_force), R.touch[k][g].age += dt; }
        if (R.touch[k][g].on && (R.touch[k][g].age >= 0.05f || R.touch[k][g].peak >= least + 350)) { R.touch[k][g].on = 0; if (R.touch[k][g].peak >= least) best = fmaxf(best, R.touch[k][g].peak); } }
    ev* e = &R.land[k][R.side[k]]; ev_move(e, V->position); if (best < 0 || g_ms - R.clank[k] < 300) return; float x = unit((best - least) / 350); x = x * x * (3 - 2 * x);
    if (e->playing) { ev_stop(e); e = &R.land[k][R.side[k] ^= 1]; } R.clank[k] = g_ms; start(e, r, V->position); e->command = 0.85f * (0.35f + 0.65f * x);
}
static void foley(struct rx_session* s, float dt) {
    const float mph = V->speed * MPH; const int windy = mph >= 25 && !V->wrecked; if (windy && !R.wind.playing) start(&R.wind, g_wind, V->position); ev_param(&R.wind, "factor", windy ? unit((mph - 25) / 25) : 0);
    const int c = V->vehicle_class; if (c == RX_VA_CLASS_MX) { landing(0, g_land[0], 100, dt); ev_move(&R.chain, V->position); if (V->below_half && !R.chain.playing) start(&R.chain, g_chain, V->position); } else if (c == RX_VA_CLASS_ATV) landing(0, g_land[0], 200, dt); else { landing(0, g_land[0], c == RX_VA_CLASS_UTV ? 1750 : 2000, dt); landing(1, g_land[1], c == RX_VA_CLASS_UTV ? 200 : 300, dt); }
    for (int k = 0; k < 6; k++) { if (!R.flag[k]) continue; R.flag[k] = 0; const float* at = snd_core->first_person(s) ? ev_ears : g_pelvis ? g_pelvis : V->position; if (R.vocal[k].playing) ev_move(&R.vocal[k], at); else start(&R.vocal[k], g_vocal[k], at); }
}
static void vocal(uint32_t vehicle, int k) { if (vehicle && V && vehicle == V->vehicle && k >= 0 && k < 6) R.flag[k] = 1; }
/* ---- collisions ---- */
typedef struct { int on; rx_sound_contact c; float ms; uint32_t frame; int roll_sound; ev *impact, *roll; } record;
static record g_rec[75]; static ev g_hit[25]; static uint32_t g_contact, g_vocal_serial;
static float level_of(float s) { const float v = s / 35 * 10; return v >= 10 ? 10 : v > 0 ? v : 0; }
static int heavy(int c) { return c == RX_SC_PHYSICS_ENTITY || c == RX_SC_COLLISION_ENTITY; }
static ev* hit_event(void) {
    ev* p = NULL; float fd = -1; for (int i = 0; i < 25; i++) { if (!g_hit[i].playing) { p = &g_hit[i]; break; } const float d = far2(g_hit[i].at, ev_ears); if (d > fd) fd = d, p = &g_hit[i]; }
    ev_cut(p); for (int i = 0; i < 75; i++) { if (g_rec[i].impact == p) g_rec[i].impact = NULL; if (g_rec[i].roll == p) g_rec[i].roll = NULL, g_rec[i].roll_sound = -1; } return p;
}
static void hit_play(record* r) {
    rx_sound_contact* c = &r->c; const int va = c->class_a == RX_SC_VEHICLE, vb = c->class_b == RX_SC_VEHICLE, forest = c->b && c->class_b == RX_SC_FOREST, ra = (c->flags & RX_SCF_RIDER_A) != 0, rb = (c->flags & RX_SCF_RIDER_B) != 0, soft = (c->flags & RX_SCF_SOFT) != 0; const int sa = c->sound_a, sb = !c->b || forest ? c->sound_override : c->sound_b;
    if (soft && forest) c->strength_a *= 0.2f, c->strength_b *= 0.2f; if (ra) c->strength_a *= 0.4f, c->strength_b *= 0.4f; if (va && c->class_b == RX_SC_TERRAIN) c->strength_a *= 5; if (vb && c->class_a == RX_SC_TERRAIN) c->strength_b *= 5; if (va && vb) c->strength_a *= 6, c->strength_b *= 6;
    if (c->b) { if (heavy(c->class_a) && heavy(c->class_b)) c->strength_a = c->strength_b = fmaxf(c->strength_a, c->strength_b); if ((ra || va) && heavy(c->class_b)) c->strength_b = fmaxf(c->strength_a, c->strength_b); }
    const float lv[2] = {level_of(c->strength_a), level_of(c->strength_b)};
    for (int k = 0; k < 2; k++) { if (soft ? !k || !c->material_a : !(k ? c->material_a : c->material_b)) continue; const uint32_t who = k ? c->vocal_b : c->vocal_a; const int may = (c->flags & (k ? RX_SCF_VOCAL_B : RX_SCF_VOCAL_A)) != 0;
        if ((k ? vb : va) && may && lv[k] >= 5) vocal(who, 4); if ((k ? rb : ra) && (k ? c->class_a : c->class_b) != RX_SC_WATER && may && lv[k] >= 5) vocal(who, c->flags & (k ? RX_SCF_RAGDOLL_B : RX_SCF_RAGDOLL_A) ? 4 : 3);
        const int id = k ? sb : sa; const ev_ref n = id >= 0 && id < SND_COLLISIONS && *L->collision[id] ? g_name[id] : g_name[0]; if (n.e) { r->impact = hit_event(); start(r->impact, n, c->position); ev_param(r->impact, "force", lv[k]); } if (sa == sb) break; }
}
static void hit_roll(record* r, int sound) {
    const float v = r->c.slide_speed * MPH, f = unit(r->c.slide_kind == 1 ? v / 100 : r->c.slide_kind == 2 ? v / 40 : r->c.slide_kind == 3 ? v / 20 : r->c.strength_a / 35); if (sound != r->roll_sound && r->roll) { ev_cut(r->roll); r->roll = NULL; }
    if (!r->roll) { r->roll_sound = sound; const ev_ref n = sound >= 0 && sound < 16 ? g_surface[sound].skid : (ev_ref){0}; if (!n.e) return; ev* e = hit_event(); r->roll = e; r->roll_sound = sound; start(e, n, r->c.position); } else ev_move(r->roll, r->c.position); ev_param(r->roll, "skidfactor", f);
}
static void hit_add(const rx_sound_contact* c, uint32_t frame) {
    record *r = NULL, *room = NULL; const int soft = c->class_b == RX_SC_FOREST ? c->flags & RX_SCF_SOFT : 0;
    for (int i = 0; i < 75 && !r; i++) { record* q = &g_rec[i]; if (!q->on) { if (!room) room = q; } else if (q->c.a == c->a && q->c.b == c->b && (q->c.class_b == RX_SC_FOREST ? q->c.flags & RX_SCF_SOFT : 0) == soft) r = q; }
    const float sa = c->strength_a, sb = c->strength_b > 0 ? c->strength_b : sa;
    if (!r) { if (!room) return; memset(room, 0, sizeof *room); room->on = 1; room->c = *c; room->c.strength_b = sb; room->ms = g_ms; room->frame = frame; room->roll_sound = -1; hit_play(room); return; }
    r->ms = g_ms; if (frame == r->frame) { if (sa > r->c.strength_a || sb > r->c.strength_b) memcpy(r->c.position, c->position, 12); r->c.strength_a = fmaxf(r->c.strength_a, sa); r->c.strength_b = fmaxf(r->c.strength_b, sb); } else { r->c.strength_a = sa; r->c.strength_b = sb; memcpy(r->c.position, c->position, 12); }
    r->c.zone = c->zone; r->c.slide_speed = c->slide_speed; r->c.slide_kind = c->slide_kind;
    if (r->c.flags & RX_SCF_SOFT && (!r->impact || !r->impact->playing) && r->c.b && r->c.class_b == RX_SC_FOREST) { r->impact = NULL; hit_play(r); } else if (r->c.b && r->c.class_b == RX_SC_TERRAIN) hit_roll(r, r->c.zone); else if (r->c.b && r->c.class_b == RX_SC_COLLISION_ENTITY && r->c.flags & RX_SCF_SLIDE_B) hit_roll(r, 8 + r->c.object_material);
}
/* the manager's own: splashes, and tyres that meet another object */
static void rider_hits(void) {
    const float mph = V->speed * MPH; rx_sound_contact b; memset(&b, 0, sizeof b); b.a = V->vehicle; b.class_a = RX_SC_VEHICLE; b.sound_a = R.s.sound_feature0; b.material_a = R.s.material; b.vocal_a = V->vehicle; b.flags = V->vehicle_kind <= 1 ? RX_SCF_VOCAL_A : 0; b.strength_a = mph; b.zone = -1;
    rx_sound_contact w = b; w.flags |= RX_SCF_SOFT; w.sound_override = w.sound_b = 37; w.material_b = 5; if (V->water > 0 && !R.water && V->airborne) { memcpy(w.position, V->position, 12); hit_add(&w, g_st.frame); }
    for (int g = 0; g < R.s.wheel_count && g < 4; g++) { const rx_sound_wheel* q = &R.s.wheels[g]; if (q->flags & RX_SW_WATER_ENTERED && (R.landed[g] || q->flags & RX_SW_AIR)) { memcpy(w.position, q->position, 12); hit_add(&w, g_st.frame); }
        if (q->contact_id != -1 && q->contact_id != R.prev.wheels[g].contact_id && q->contact) { const float *n = q->normal, *v = R.s.velocity, nn = n[0] * n[0] + n[1] * n[1] + n[2] * n[2], vv = v[0] * v[0] + v[1] * v[1] + v[2] * v[2], dot = nn > 0 && vv > 0 ? fabsf(n[0] * v[0] + n[1] * v[1] + n[2] * v[2]) / sqrtf(nn * vv) : 0;
            rx_sound_contact t = b; t.b = q->contact; t.class_b = q->contact_class; t.sound_b = q->contact_sound; t.material_b = q->contact_material; t.strength_a = dot * mph * 0.3f; memcpy(t.position, q->position, 12); hit_add(&t, g_st.frame); } }
}
static void contacts(void) {
    if (g_st.contact_serial < g_contact) g_contact = 0; uint32_t n = g_contact; if (g_st.contact_serial - n > RX_SOUND_CONTACTS) n = g_st.contact_serial - RX_SOUND_CONTACTS; while (++n <= g_st.contact_serial) { const rx_sound_contact* c = &g_st.contacts[n % RX_SOUND_CONTACTS]; if (c->serial == n) hit_add(c, c->frame); } g_contact = g_st.contact_serial;
    for (int i = 0; i < 75; i++) if (g_rec[i].on && g_ms - g_rec[i].ms > 200) { if (g_rec[i].roll) ev_stop(g_rec[i].roll); g_rec[i].on = 0; g_rec[i].impact = g_rec[i].roll = NULL; }
    if (g_st.rider_sound_serial < g_vocal_serial) g_vocal_serial = 0; for (int i = 0; i < RX_SOUND_RIDER_SOUNDS; i++) if (g_st.rider_sounds[i].serial > g_vocal_serial && g_st.rider_sounds[i].serial <= g_st.rider_sound_serial) vocal(g_st.rider_sounds[i].vehicle, g_st.rider_sounds[i].slot); g_vocal_serial = g_st.rider_sound_serial;
}
/* ---- the crowd, the ambience, the announcer ---- */
static void nearest(const snd_emitter* e, float to[3]) {
    const float(*p)[3] = (const float(*)[3])g_pt + e->point; memcpy(to, p[0], 12); float best = 1e30f;
    for (int i = 0; i + 1 < e->npoints; i++) { float ab[3], q[3], dot = 0, len = 0; for (int j = 0; j < 3; j++) ab[j] = p[i + 1][j] - p[i][j], dot += (ev_ears[j] - p[i][j]) * ab[j], len += ab[j] * ab[j]; float t = dot / len; t = t > 1 ? 1 : t >= 0 ? t : 0; for (int j = 0; j < 3; j++) q[j] = p[i][j] + ab[j] * t; const float d = far2(q, ev_ears); if (d < best) best = d, memcpy(to, q, 12); }
}
static struct { ev e[4]; float at[3]; int in; } g_stand[64]; static uint32_t g_reaction, g_cue; static struct { char path[RX_SOUND_CUE_PATH + 16]; ev e; } g_cues[24]; static ev g_script[8];
/* lower case, with the tokens a path may hold: the activity's voices, English, the PC's own */
static void tokens(const char* q, char* p, size_t room) {
    size_t o = 0; while (*q && o < room - 1) { static const char* const t[3] = {"[PLATFORM]", "[LOC]", "[FORMAT]"}; const char* const to[3] = {"PC", "ENG", g_format}; int k = 0; while (k < 3 && strncasecmp(q, t[k], strlen(t[k]))) k++; const char* z = k < 3 ? to[k] : q; const size_t n = k < 3 ? strlen(z) : 1; for (size_t i = 0; i < n && o < room - 1; i++) p[o++] = z[i] >= 'A' && z[i] <= 'Z' ? z[i] + 32 : z[i]; q += k < 3 ? strlen(t[k]) : 1; } p[o] = 0;
}
static void place(void) {
    const rx_sound_crowd* w = &g_st.crowd; const int on = w->valid && w->type >= 0 && w->type <= 1 && w->size >= 0 && S.crowd; if (on) crowd_open(w->type);
    for (uint32_t i = 0; i < L->emitters && i < 64; i++) { const snd_emitter* m = &g_em[i]; float at[3]; nearest(m, at); const float d = sqrtf(far2(at, ev_ears)); ev* e = g_stand[i].e;
        if (m->kind) { const ev_ref r = g_em_ref[i]; e->channel = 1 + CH_EFFECTS; if (!r.e || !m->start) continue; if (r.e->is3d) { e->min = m->min; e->max = m->max; ev_move(e, at); } if (d < m->max && !e->playing) start(e, r, at); else if (!r.e->is3d && d > m->max) ev_stop(e); continue; }
        g_stand[i].in = on && d < m->max; if (!g_stand[i].in) { for (int k = 0; k < 4; k++) ev_stop(&e[k]); continue; }
        memcpy(g_stand[i].at, at, 12); for (int k = 0; k < 4; k++) e[k].kind = 1 + k, e[k].min = m->min, e[k].max = m->max, ev_move(&e[k], at); if (!e->playing) start(e, g_crowd_ref[0], at); ev_param(e, "crowd_momentum", w->momentum); }
    if (w->reaction_serial < g_reaction) g_reaction = 0; for (int k = 0; k < RX_SOUND_REACTIONS; k++) { const uint32_t n = w->reactions[k].serial; const int kind = w->reactions[k].kind; if (n <= g_reaction || n > w->reaction_serial || kind < 1 || kind > 3 || !on) continue; for (uint32_t i = 0; i < L->emitters && i < 64; i++) if (!g_em[i].kind && g_stand[i].in) start(&g_stand[i].e[kind], g_crowd_ref[kind], g_stand[i].at); } g_reaction = w->reaction_serial;
    if (g_st.cue_serial < g_cue) g_cue = 0; for (uint32_t n = g_st.cue_serial > g_cue + RX_SOUND_CUES ? g_st.cue_serial - RX_SOUND_CUES + 1 : g_cue + 1; n <= g_st.cue_serial; n++) { const rx_sound_cue* c = &g_st.cues[n % RX_SOUND_CUES]; if (c->serial != n || !*c->path) continue; char p[sizeof g_cues[0].path]; tokens(c->path, p, sizeof p);
        int k = 0; while (k < 23 && *g_cues[k].path && strcmp(g_cues[k].path, p)) k++; strcpy(g_cues[k].path, p); g_cues[k].e.channel = 1 + CH_EFFECTS; const ev_ref r = ev_find(p); if (!r.e) printf("no cue %s\n", p); start(&g_cues[k].e, r, ev_ears); } g_cue = g_st.cue_serial;
}
static void scripts(struct rx_session* s) {
    static rx_scenario_sound q[8]; const int n = rx_session_scenario_sounds(s, q, 8); for (int i = 0; i < n && i < 8; i++) { char p[128]; int k; tokens(q[i].event, p, sizeof p); for (k = 0; k < 7 && g_script[k].playing; k++) ; g_script[k].channel = 1 + CH_SCENARIO; const ev_ref r = ev_find(p); if (!r.e) printf("no scenario sound %s\n", p); start(&g_script[k], r, q[i].has_position ? q[i].position : ev_ears); }
}
/* ---- the songs: the game's own player says which list and when ---- */
static void songs(void) {
    static int on, at, score = -1; const rx_sound_music* m = &g_st.music; if (!m->valid) return; const int k = m->kind >= 0 && m->kind < 32 ? m->kind : 0; if (g_music_again) g_music_again = on = 0, score = -1;
    if (m->mode == 4 && m->score_current >= 0 && !(m->flags & 8)) { if (score != m->score_current && m->score_current < (int)C->scores) { score = m->score_current; on = 0; song(&C->score[score], C->score_in[k], 0); } } else if (score >= 0) { score = -1; mus_stop(m->flags & 8 ? C->score_out[k] : 0); }
    if (m->mode == 2 && m->current >= 0 && !(m->flags & 8)) { const int n = m->count < RX_SOUND_PLAYLIST ? m->count : RX_SOUND_PLAYLIST; if (!on) { on = 1; for (at = 0; at < n && m->playlist[at] != m->current; at++) ; if (m->current < (int)C->songs) song(&C->song[m->current], C->song_in[k], 0); } else if (!mus_playing() && n > 0) { at = (at + 1) % n; const int t = m->playlist[at]; if (t >= 0 && t < (int)C->songs) song(&C->song[t], 0, 0); } }
    else if (on) { on = 0; mus_stop(1); }
}
void sound_race(struct rx_session* s, float dt, const rx_camera* c, const float* pelvis) {
    if (!C || !L) return; ev_listener(c->position, c->right); g_ms += dt * 1000; g_pelvis = pelvis; V = local(s); if (!state(s)) { sound_idle(dt); return; } for (int i = 0; i < CHANNELS; i++) ev_mix[i] = g_st.channel_mix[i];
    const rx_sound_rider* r = NULL; for (int i = 0; V && i < g_st.rider_count && i < RX_SOUND_RIDERS; i++) if (g_st.riders[i].vehicle == V->vehicle) r = &g_st.riders[i];
    if (V && r) { engine_load(V->engine_size); if (!g_land[0].e) { const int car = V->vehicle_class > RX_VA_CLASS_ATV; g_land[0] = ev_find(car ? "vehicle_foley_01/machine_foley_large/landing_heavy" : "vehicle_foley_01/bike_foley/landing"); if (car) g_land[1] = ev_find("vehicle_foley_01/machine_foley_large/landing_light"); }
        R.prev = R.have ? R.s : *r; R.s = *r; if (!R.have) R.airborne = V->airborne, R.water = V->water; for (int w = 0; w < 4; w++) { const int air = r->wheels[w].flags & RX_SW_AIR; R.landed[w] = !air && R.prev.wheels[w].flags & RX_SW_AIR; if (air) R.in_air[w] += dt; else { if (R.landed[w]) R.last_air[w] = R.in_air[w]; R.in_air[w] = 0; } }
        engine_frame(s, &g_va, V, dt); rider_hits(); drive_on(); foley(s, dt); R.airborne = V->airborne; R.water = V->water; R.have = 1; }
    contacts(); if (!g_lot) place(), scripts(s), songs(); sound_idle(dt);
}
/* from the lot to the race: silence, and as if nothing had been ridden */
static void lot_forget(void) {
    ev_cut_all();
#ifdef __vita__
    sceKernelDelayThread(40000); /* the mixer is done with their samples */
#endif
    ev_drop(g_kept); free(L); free(g_em); free(g_em_ref); free(g_pt); L = NULL; g_em = NULL; g_em_ref = NULL; g_pt = NULL; memset(g_surface, 0, sizeof g_surface); memset(g_name, 0, sizeof g_name);
    R.have = R.airborne = R.now = 0; R.cur = -1; R.clank[0] = R.clank[1] = -1e9f; memset(R.touch, 0, sizeof R.touch); memset(R.flag, 0, sizeof R.flag); memset(R.in_air, 0, sizeof R.in_air); g_contact = g_vocal_serial = 0; engine_forget(); snd_core = &OWN; g_lot = 0;
}
