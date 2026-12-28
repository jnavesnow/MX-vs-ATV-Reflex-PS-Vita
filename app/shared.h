/* what main.c (memory, programs, the bike and rider) offers the menus in ui/ */
#pragma once
#include <psp2/gxm.h>
#include <stdint.h>
#include "pack.h"
#include "../ui/ui.h"
#define DIR "ux0:data/reflex/"
#define APP_ID_TOO "ux0:data/GRMP00001/appid.txt" /* the Photon App ID of the same player's Granny port, when reflex/appid.txt is not there */
void say(const char* f, ...);
double now_ms(void);
void* gfx_memory(uint32_t bytes);                      /* video memory, kept */
pack_vert* gfx_room(int quads);                        /* corners for this picture, one after another; NULL when it is full */
void gfx_quads(const SceGxmTexture* t, const pack_vert* v, int quads, const float tint[4]); /* in the layouts' 1280 x 720 */
void gfx_triangles(const pack_vert* v, int triangles); /* by the corners' own colours */
void gfx_flat(void);                                   /* no depth: before any of the two */
/* the bike and rider standing in the menus */
int gfx_show(const body_choice* c);                    /* loads them; the ones before go */
typedef struct { int bikes, riders, bike_nodes, rider_nodes, is_mx; const float (*bike_rest)[16]; const float (*rider_rest)[16]; const char (*rider_name)[48]; const int32_t* rider_parent; float bike_floor, bike_xmax, bike_zmax, rider_floor; } gfx_shown;
const gfx_shown* gfx_facts(void);
void gfx_parts(uint32_t key, int model, const int* parts, int n); /* what the vehicle of that key is made of, if bodies.pack does not hold it whole */
void gfx_body(const float (*bike)[16], int nb, const float (*rider)[16], int nr, const float vp[16], const float lamp[4]);
int gfx_track_here(const char* level);                 /* its pack and the game's own files are on the card */
int gfx_ai_here(const char* activity, const char* level, int track, int class, int skill, int laps); /* there is a recording for it */
int gfx_field_here(const ev_choice* e); /* the same for all of a career series' races */
/* ui/models.c: the pieces to load for a vehicle and an outfit */
void models_choice(int model, const int* parts, int np, const int* gear, int ng, body_choice* out);
/* what the menus leave for the race; the race process is a new one, with all the memory to itself */
#define CHOICE_MAGIC 0x35484352u
typedef struct { uint32_t magic, go; ev_choice ev; body_choice look; int32_t model, nparts, part[32]; char title[64], place[64]; int32_t ncells; char poster[3][64], duration[64]; /* the picture and "minutes" of the practice lot's boards */ } choice_file; /* then ncells x rx_profile_cell */
int ui_load_race(const choice_file* c); /* pause menu, race display, results, name card */
int ui_choice_out(const ev_choice* e, choice_file* c); /* the look and the keys */

/* the practice lot (ui_lot.inc): its boards show the event, and "Begin Event" stands at the top once it has loaded */
void ui_lot_open(const choice_file* c); void ui_lot_board(const float m[16]); void ui_lot_draw(void); void ui_lot_wait(void);
void gfx_plane(const float* m); /* what follows is drawn on this plane of the world (NULL: the screen again) */
