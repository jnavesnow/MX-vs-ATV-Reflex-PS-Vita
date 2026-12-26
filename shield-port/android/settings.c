#include <android/log.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "settings.h"

#ifdef __ANDROID__
#define FOREST_DEFAULT 0 /* unmeasured on the SHIELD */
#define LOT_DEFAULT 0 /* a second copy of the core: not built for the SHIELD */
#define AI_DEFAULT 0 /* SPECIAL NOTE: AI riders are not measured on the SHIELD; off there */
#define FASTAI_DEFAULT 1
#else
#define FOREST_DEFAULT 3
#define LOT_DEFAULT 1
#define AI_DEFAULT 11
#define FASTAI_DEFAULT 0
#endif
#ifdef __ANDROID__
#define WATER_DEFAULT 0 /* a large surface: not measured on the SHIELD yet */
#define SCREENS_DEFAULT 1
#else
#define WATER_DEFAULT 1
#define SCREENS_DEFAULT 2
#endif
static const settings MODES[] = {
    {"performance", 0.6f, 0.6f, 50, 4, 1, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 1, 1, 0, 0, 0, 95, 1, FASTAI_DEFAULT, 1.0f, 4, 0, 0, 0},
    {"original", 1.0f, 1.0f, 50, 4, 1, 0, 1, 1, 1, 1, 0, WATER_DEFAULT, 1, 1, WATER_DEFAULT, SCREENS_DEFAULT, 1, FOREST_DEFAULT, LOT_DEFAULT, AI_DEFAULT, 95, 1, FASTAI_DEFAULT, 1.0f, 4, 0, 0, 0}, /* people are off until they look right: people=1 */
};
settings g_settings = {"performance", 0.6f, 0.6f, 50, 4, 1, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 1, 1, 0, 0, 0, 95, 1, FASTAI_DEFAULT, 1.0f, 4, 0, 0, 0};

void settings_load(const char* path) {
    char line[128];
    FILE* f = fopen(path, "r");
    while (f && fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        char* v = strchr(line, '=');
        if (!v || line[0] == '#') continue;
        *v++ = 0;
        if (!strcmp(line, "mode")) {
            for (unsigned i = 0; i < sizeof MODES / sizeof *MODES; i++)
                if (!strcmp(v, MODES[i].mode)) g_settings = MODES[i];
        } else if (!strcmp(line, "small_object_distance")) g_settings.small_object_distance = (float)atof(v);
        else if (!strcmp(line, "detail_distance")) g_settings.detail_distance = (float)atof(v);
        else if (!strcmp(line, "frame_lead_ms")) g_settings.frame_lead_ms = (float)atof(v);
        else if (!strcmp(line, "present_ms")) g_settings.present_ms = (float)atof(v);
        else if (!strcmp(line, "priority")) g_settings.priority = atoi(v);
        else if (!strcmp(line, "frame_log")) g_settings.frame_log = atoi(v);
        else if (!strcmp(line, "stitch_ground")) g_settings.stitch_ground = atoi(v);
        else if (!strcmp(line, "sharp_ground")) g_settings.sharp_ground = atoi(v);
        else if (!strcmp(line, "sky")) g_settings.sky = atoi(v);
        else if (!strcmp(line, "people")) g_settings.people = atoi(v);
        else if (!strcmp(line, "bike_shadow")) g_settings.bike_shadow = atoi(v);
        else if (!strcmp(line, "dirt")) g_settings.dirt = atoi(v);
        else if (!strcmp(line, "screens")) g_settings.screens = atoi(v);
        else if (!strcmp(line, "tonemap")) g_settings.tonemap = atoi(v);
        else if (!strcmp(line, "forest")) g_settings.forest = atoi(v);
        else if (!strcmp(line, "lot")) g_settings.lot = atoi(v);
        else if (!strcmp(line, "ai_riders")) g_settings.ai_riders = atoi(v) < 0 ? 0 : atoi(v) > 11 ? 11 : atoi(v);
        else if (!strcmp(line, "ai_skill")) g_settings.ai_skill = atoi(v) < 0 ? 0 : atoi(v) > 120 ? 120 : atoi(v);
        else if (!strcmp(line, "ghost_contact")) g_settings.ghost_contact = atoi(v) != 0;
        else if (!strcmp(line, "inspect")) g_settings.inspect = atoi(v);
        else if (!strcmp(line, "model_lod")) g_settings.model_lod = atoi(v) != 0;
        else if (!strcmp(line, "trim")) g_settings.trim = atoi(v) & 5;
        else if (!strcmp(line, "max_steps")) g_settings.max_steps = atoi(v) < 2 ? 2 : atoi(v) > 4 ? 4 : atoi(v);
        else if (!strcmp(line, "render_scale")) g_settings.render_scale = fminf(fmaxf((float)atof(v), 0.5f), 1.0f);
        else if (!strcmp(line, "fast_ai")) g_settings.fast_ai = atoi(v) != 0;
        else if (!strcmp(line, "water")) g_settings.water = atoi(v);
        else if (!strcmp(line, "extras")) g_settings.extras = atoi(v);
        else if (!strcmp(line, "crew_chiefs")) g_settings.crew_chiefs = atoi(v);
    }
    if (f) fclose(f);
    __android_log_print(ANDROID_LOG_INFO, "rxview", "settings: mode %s, small objects %.2f, detail %.2f", g_settings.mode, g_settings.small_object_distance, g_settings.detail_distance);
}
