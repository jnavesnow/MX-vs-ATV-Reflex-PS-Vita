#include "settings.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
settings g_set = {1, 1, 0, 3, 1, 1, 0, 1, 1, {1, 60, 75, 100, 1, 100}, 1, 50, 0, .dirt_detail = 2};
static const struct { const char* name; int* value; int least, most; } S[] = {
    {"bike_shadow", &g_set.bike_shadow, 0, 1}, {"dirt", &g_set.dirt, 0, 1}, {"dirt_detail", &g_set.dirt_detail, 0, 2}, {"speed_line", &g_set.show_speed, 0, 1}, {"riders", &g_set.riders, 0, 6}, {"rider_contact", &g_set.rider_contact, 0, 1},
    {"practice_lot", &g_set.lot, 0, 1}, {"preload", &g_set.preload, 0, 1}, {"unlock_everything", &g_set.everything, 0, 1}, {"memory_limit", &g_set.limit, 0, 1}, {"sound", &g_set.sound.on, 0, 1}, {"music_volume", &g_set.sound.music, 0, 100}, {"engine_volume", &g_set.sound.engine, 0, 100},
    {"effects_volume", &g_set.sound.effects, 0, 100}, {"crowd_sound", &g_set.sound.crowd, 0, 1}, {"menu_volume", &g_set.sound.menu, 0, 100}, {"camera", &g_set.camera, 0, 3}, {"brightness", &g_set.brightness, 45, 55}, {"rules_seen", &g_set.rules_seen, 0, 32767}, {"hud_hidden", &g_set.hud, 0, 1}, {"first_person_view", &g_set.inside_view, -10, 40}, {"first_person_rigid", &g_set.rigid, 0, 1}, {"first_person_back", &g_set.inside_back, 0, 20}};
enum { N = sizeof S / sizeof *S };
static char g_path[128]; static int g_file[N]; /* what the file says */
static int known(const char* line, int* value, int* end) {
    char k[64]; int at = 0; if (sscanf(line, " %63[^= \t\n] =%d%n", k, value, &at) < 2) return -1; *end = at;
    for (int i = 0; i < N; i++) if (!strcmp(k, S[i].name)) return i; return -1;
}
void settings_read(const char* path) {
    snprintf(g_path, sizeof g_path, "%s", path); FILE* f = fopen(path, "r"); char line[400]; int v, end; if (f) { while (fgets(line, sizeof line, f)) { const int i = known(line, &v, &end); if (i >= 0) *S[i].value = v < S[i].least ? S[i].least : v > S[i].most ? S[i].most : v; } fclose(f); }
    for (int i = 0; i < N; i++) g_file[i] = *S[i].value;
}
void settings_save(void) {
    int any = 0; for (int i = 0; i < N; i++) any |= g_file[i] != *S[i].value; if (!any || !*g_path) return;
    static char out[16384]; int n = 0, done[N] = {0}; char line[400]; FILE* f = fopen(g_path, "r");
    if (f) { while (fgets(line, sizeof line, f) && n < (int)sizeof out - 500) { int v, end; const int i = known(line, &v, &end); if (i < 0) n += sprintf(out + n, "%s", line); else { done[i] = 1; n += sprintf(out + n, "%s=%d%s", S[i].name, *S[i].value, line + end); } } fclose(f); if (n && out[n - 1] != '\n') out[n++] = '\n'; }
    for (int i = 0; i < N; i++) if (!done[i] && g_file[i] != *S[i].value) n += sprintf(out + n, "%s=%d\n", S[i].name, *S[i].value);
    char spare[140]; snprintf(spare, sizeof spare, "%s.new", g_path); f = fopen(spare, "w"); if (!f) return; const int ok = fwrite(out, 1, n, f) == (size_t)n; if (fclose(f) || !ok) return;
    remove(g_path); if (!rename(spare, g_path)) for (int i = 0; i < N; i++) g_file[i] = *S[i].value;
}
