/* All of the game's sound, for the app. sound_open first; the rest does nothing without it. Of these only sfx_ui (ui/sfx.h) and sound_pause may come from another thread than the one that opened it. */
#pragma once
struct rx_session; struct rx_camera;
typedef struct { int on, music, engine, effects, crowd, menu; } sound_settings; /* on, crowd: 0 or 1; the others percent (the original's own: music 60, engine 75) */
void sound_first(void);
int sound_open(const char* dir, const sound_settings* s);                       /* dir: with a slash at its end */
void sound_volumes(const sound_settings* s);                                    /* other volumes from here on */
void sound_race_open(struct rx_session* s, const char* level, const char* activity); /* reads what this race can play */
void sound_lot_open(struct rx_session* s, const void* core);        /* the practice lot, ridden in the second core (core: race.h's core_calls): the ride alone, no music (the original ends it when it loads) */
void sound_race(struct rx_session* s, float dt, const struct rx_camera* c, const float* pelvis); /* after every step */
void sound_idle(float dt);                                                      /* instead of it: in the menus, and while paused */
void sound_pause(int on);
void sound_close(void);                                                         /* fades out: about a third of a second */
extern int sound_events_played, sound_in_heap; /* sound_in_heap: 1 while something else is in the memory apart */
