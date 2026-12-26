/* The game's sound events (FMOD Event projects), played by the original's rules, after OpenReflex's OriginalAudio.cs. One thread only. */
#pragma once
#include "mix.h"
typedef struct snd_bank snd_bank;
typedef struct { const snd_bank* b; const snd_event* e; } ev_ref;
typedef struct ev_slot ev_slot;
typedef struct ev { ev_ref ref; int playing, stopping, keyed, ticked, quiet, channel, kind, pick, listed, nslots; float at[3], param[8], gain, pitch, command, fade, rate, heard, min, max, loud; ev_slot* slots; struct ev* next; } ev; /* zeroed: never played. channel, kind: 1 + the one set by its owner; max > 0: its owner's distances */
/* wanted: NULL all of its events, else only those it says yes to are kept in memory. NULL when it is not there */
snd_bank* ev_load(const char* path, int (*wanted)(const char* event)); unsigned ev_bytes(void);
ev_ref ev_find(const char* path);
void ev_play(ev* e, ev_ref r, const float at[3]);     /* at: NULL where it was, or nowhere */
void ev_stop(ev* e);                                   /* ends its loops, what was struck rings out */
void ev_cut(ev* e);
void ev_param(ev* e, const char* name, float v);       /* lower case */
void ev_first_param(ev* e, float v);
float ev_param_max(ev_ref r, const char* name);          /* 0 without it */
void ev_move(ev* e, const float at[3]);
void ev_listener(const float at[3], const float right[3]);
extern float ev_ears[3], ev_volume[CHANNELS], ev_mix[CHANNELS]; /* where the listener is; the settings' volumes; the level's own mix */
void ev_tick(float dt);
float ev_rand(void);
extern int ev_live, ev_held; /* held: what belongs to the game stands still (snd_hold too) */

void ev_cut_all(void); void* ev_mark(void); void ev_drop(void* mark);
