/* ux0:data/reflex/settings.txt, "name=number" a line: read at every start, changed by the Options pages */
#pragma once
#include "../sound/sound.h"
typedef struct {
    int bike_shadow, dirt, show_speed, riders, rider_contact, lot, everything, limit, preload; /* limit: the memory limit, app/guard.inc */
    sound_settings sound;
    int camera, brightness, hud, rules_seen; /* the original's own values: 0 to 3, 45 to 55, 0 is on */
    int dirt_detail; /* sharper dirt near the rider, app/dirt.inc: 0 off, 1 high, 2 highest */ int rigid; /* 1: the first person camera does not lean to the side */ int inside_back; /* tenths of a foot the first person camera stands back from the original's place */ int inside_view; /* degrees added to the original's first person view, from top to bottom; 0: as it was */
} settings;
extern settings g_set;
void settings_read(const char* path);
void settings_save(void); /* only the lines whose number changed; the rest of the file stays as it is */
