/* ux0:data/reflex/settings.txt, "name=number" a line: read at every start, changed by the Options pages */
#pragma once
#include "../sound/sound.h"
typedef struct {
    int bike_shadow, dirt, show_speed, riders, rider_contact, lot, everything, limit; /* limit: the memory limit, app/guard.inc */
    sound_settings sound;
    int camera, brightness, hud, rules_seen; /* the original's own values: 0 to 3, 45 to 55, 0 is on */
} settings;
extern settings g_set;
void settings_read(const char* path);
void settings_save(void); /* only the lines whose number changed; the rest of the file stays as it is */
