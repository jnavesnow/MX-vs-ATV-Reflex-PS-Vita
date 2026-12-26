#include <GLES2/gl2.h>
#include <android/log.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "screens.h"
#include "settings.h"

#ifndef DATA_DIR
#define DATA_DIR "/data/local/tmp/rxsmoke"
#endif
#define say(...) __android_log_print(ANDROID_LOG_INFO, "rxview", __VA_ARGS__)

#define NSCREENS 6
static struct {
    char target[96];
    GLuint tex;
    uint16_t* frames; /* tw x th each, one after another */
    int tw, th, count, shown;
    float fps;
} g_screen[NSCREENS];
static int g_nscreens;

void screens_reset(void) {
    for (int i = 0; i < g_nscreens; i++) {
        glDeleteTextures(1, &g_screen[i].tex);
        free(g_screen[i].frames);
    }
    g_nscreens = 0;
}
static int power_of_two(int v) { int p = 1; while (p < v) p *= 2; return p; }

void screens_add(const char* target, const char* video) {
    if (!g_settings.screens || g_nscreens == NSCREENS || strstr(video, "ColorRef")) return; /* light colour maps are not screens */
    for (int i = 0; i < g_nscreens; i++)
        if (!strcmp(g_screen[i].target, target)) return;
    char path[512];
    snprintf(path, sizeof path, DATA_DIR "/screens/%s.rxs", video);
    FILE* f = fopen(path, "rb");
    uint8_t head[12];
    if (!f || fread(head, 1, 12, f) != 12 || memcmp(head, "RXS1", 4)) {
        say("screen %s: no frames at %s", target, path);
        if (f) fclose(f);
        return;
    }
    uint16_t h[4];
    memcpy(h, head + 4, 8);
    const int w = h[0], hgt = h[1], count = g_settings.screens > 1 ? h[2] : 1;
    /* a power of two, so it can repeat like any other texture */
    const int tw = power_of_two(w), th = power_of_two(hgt);
    uint16_t* in = malloc((size_t)w * hgt * 2);
    uint16_t* all = malloc((size_t)tw * th * 2 * count);
    int got = 0;
    if (g_settings.screens == 1) fseek(f, (long)(w * hgt * 2) * (h[2] / 4), SEEK_CUR); /* a still: a quarter of the way in, past the opening wipe */
    for (; in && all && got < count && fread(in, 2, (size_t)w * hgt, f) == (size_t)w * hgt; got++)
        for (int y = 0; y < th; y++)
            for (int x = 0; x < tw; x++) all[(size_t)got * tw * th + (size_t)y * tw + x] = in[y * hgt / th * w + x * w / tw];
    fclose(f);
    free(in);
    if (!got) { free(all); return; }
    GLuint id;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 2);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, tw, th, 0, GL_RGB, GL_UNSIGNED_SHORT_5_6_5, all);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    snprintf(g_screen[g_nscreens].target, sizeof g_screen[0].target, "%s", target);
    g_screen[g_nscreens].tex = id;
    g_screen[g_nscreens].frames = all;
    g_screen[g_nscreens].tw = tw, g_screen[g_nscreens].th = th;
    g_screen[g_nscreens].count = got;
    g_screen[g_nscreens].shown = 0;
    g_screen[g_nscreens].fps = h[3] / 10.0f;
    g_nscreens++;
    say("screen %s: %s, %d frames %dx%d", target, video, got, tw, th);
}

unsigned screens_texture(const char* name) {
    for (int i = 0; i < g_nscreens; i++)
        if (!strcmp(g_screen[i].target, name)) return g_screen[i].tex;
    return 0;
}

void screens_update(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    const double now = (double)t.tv_sec + t.tv_nsec * 1e-9;
    for (int i = 0; i < g_nscreens; i++) {
        if (g_screen[i].count < 2) continue;
        const int k = (int)((long long)(now * g_screen[i].fps) % g_screen[i].count);
        if (k == g_screen[i].shown) continue;
        g_screen[i].shown = k;
        glBindTexture(GL_TEXTURE_2D, g_screen[i].tex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 2);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, g_screen[i].tw, g_screen[i].th, GL_RGB, GL_UNSIGNED_SHORT_5_6_5,
                        g_screen[i].frames + (size_t)k * g_screen[i].tw * g_screen[i].th);
    }
}
