#include "mix.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __vita__
#include <psp2/audioout.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#endif
SND_TABLES
volatile uint32_t snd_us, snd_blocks, snd_worst, snd_most, snd_over;
typedef struct { int pred[2], idx[2], at; } dec; /* at: the next frame */
typedef struct {
    int gen, on, stop, fresh, loop, game; float l, r, pitch, fade; snd_filter f; const snd_sample* s; const uint8_t* data; /* the game's side, under the lock */
    float nl, nr, low[2][4]; uint32_t frac; int h[2][2], left; dec d;                                               /* the mixer's own */
} voice;
static voice g_v[MIX_VOICES]; static volatile int g_held;
/* held for a few copies at a time, never by two threads of one core */
static char g_lock; static void lock(void) { while (__atomic_test_and_set(&g_lock, __ATOMIC_ACQUIRE)) ; } static void unlock(void) { __atomic_clear(&g_lock, __ATOMIC_RELEASE); }
static int g_delta[89][16]; static uint8_t g_next[89][16];
static void tables(void) { for (int i = 0; i < 89; i++) for (int q = 0; q < 16; q++) { const int s = snd_steps[i]; int v = s >> 3, n = i + snd_moves[q]; if (q & 4) v += s; if (q & 2) v += s >> 1; if (q & 1) v += s >> 2; g_delta[i][q] = q & 8 ? -v : v; g_next[i][q] = n < 0 ? 0 : n > 88 ? 88 : n; } }
static inline int cut(int v) { return v > 32767 ? 32767 : v < -32768 ? -32768 : v; }
static void rewind_(dec* d, const int16_t first[2], const uint8_t index[2]) { d->pred[0] = first[0]; d->pred[1] = first[1]; d->idx[0] = index[0]; d->idx[1] = index[1]; d->at = 0; }
/* n frames from byte `p`'s start on; frame numbers count from there */
static void decode(dec* d, const uint8_t* p, int from, int n, int ch, int16_t* a, int16_t* b) {
    if (ch == 2) { int x = d->pred[0], i = d->idx[0], y = d->pred[1], j = d->idx[1]; for (int k = 0; k < n; k++) { const int q = p[from + k]; x = cut(x + g_delta[i][q & 15]); i = g_next[i][q & 15]; y = cut(y + g_delta[j][q >> 4]); j = g_next[j][q >> 4]; a[k] = x; b[k] = y; } d->pred[0] = x; d->idx[0] = i; d->pred[1] = y; d->idx[1] = j; }
    else { int x = d->pred[0], i = d->idx[0]; for (int k = 0; k < n; k++) { const int f = from + k, q = p[f >> 1] >> 4 * (f & 1) & 15; x = cut(x + g_delta[i][q]); i = g_next[i][q]; a[k] = x; } d->pred[0] = x; d->idx[0] = i; }
}
#define LONGEST (MIX_BLOCK * 8 + 8)
static int16_t g_t[2][LONGEST]; static int32_t g_sum[2 * MIX_BLOCK];
static void more(voice* v, const snd_sample* s, int loop, int n, int16_t* a, int16_t* b) {
    while (n > 0) { int k = s->frames - v->d.at; if (k > n) k = n; if (k <= 0) { if (loop) { rewind_(&v->d, s->first, s->index); continue; } memset(a, 0, 2 * n); if (s->channels == 2) memset(b, 0, 2 * n); v->d.at += n; return; } decode(&v->d, v->data + s->at, v->d.at, k, s->channels, a, b); v->d.at += k; a += k; b += k; n -= k; }
}
static void voice_mix(voice* v, const voice* c) {
    const snd_sample* s = c->s; const int ch = s->channels; float p = c->pitch * s->rate / MIX_RATE; if (p > 7.9f) p = 7.9f; if (p < 0.02f) p = 0.02f; const uint32_t step = (uint32_t)(p * 65536 + 0.5f);
    if (c->fresh) { rewind_(&v->d, s->first, s->index); v->frac = 0; int16_t a[2], b[2]; more(v, s, c->loop, 2, a, b); for (int i = 0; i < 2; i++) v->h[0][i] = a[i], v->h[1][i] = ch == 2 ? b[i] : a[i]; v->nl = c->l; v->nr = c->r; memset(v->low, 0, sizeof v->low); v->left = -1; }
    if (c->loop && !c->stop && c->l + c->r + v->nl + v->nr < 1e-4f) return; /* a loop nobody hears stands still */
    const int adv = (int)((v->frac + (uint64_t)step * MIX_BLOCK) >> 16);
    g_t[0][0] = v->h[0][0]; g_t[0][1] = v->h[0][1]; g_t[1][0] = v->h[1][0]; g_t[1][1] = v->h[1][1]; more(v, s, c->loop, adv, g_t[0] + 2, g_t[1] + 2);
    float l = c->l, r = c->r; if (c->stop) { if (v->left < 0) { v->left = (int)(c->fade * MIX_RATE / MIX_BLOCK); if (v->left < 0) v->left = 0; } l = v->nl * v->left / (v->left + 1); r = v->nr * v->left / (v->left + 1); v->left--; }
    int gl = (int)(v->nl * 16384 * 256), gr = (int)(v->nr * 16384 * 256); const int dl = ((int)(l * 16384 * 256) - gl) / MIX_BLOCK, dr = ((int)(r * 16384 * 256) - gr) / MIX_BLOCK; v->nl = l; v->nr = r;
    const int16_t *a = g_t[0], *b = ch == 2 ? g_t[1] : g_t[0]; int32_t* o = g_sum;
    if (gl | gr | dl | dr) {
        if (c->f.low > 0 || c->f.high > 0 || c->f.bend > 0) { /* two one-pole steps each way, 12 dB an octave as the original's; the distortion is FMOD's curve */
            const float w = -6.2831853f / MIX_RATE / p, kl = c->f.low > 0 ? 1 - expf(w * c->f.low) : 1, kh = c->f.high > 0 ? 1 - expf(w * c->f.high) : 0, bend = c->f.bend > 0 ? 2 * fminf(c->f.bend, 0.95f) / (1 - fminf(c->f.bend, 0.95f)) : 0;
            for (int e = 0; e < ch; e++) { float *z = v->low[e], x = z[0], y = z[1], g = z[2], h = z[3]; int16_t* t = g_t[e]; for (int i = 2; i < adv + 2; i++) { x += kl * (t[i] - x); y += kl * (x - y); g += kh * (y - g); const float q = y - g; h += kh * (q - h); float o = q - h; if (bend > 0) o = (1 + bend) * o / (1 + bend * fabsf(o) * (1 / 32768.0f)); t[i] = cut((int)o); } z[0] = x; z[1] = y; z[2] = g; z[3] = h; } }
        if (step == 65536 && !v->frac) for (int i = 0; i < MIX_BLOCK; i++) { o[2 * i] += a[i] * (gl >> 8) >> 14; o[2 * i + 1] += b[i] * (gr >> 8) >> 14; gl += dl; gr += dr; }
        else { uint32_t f = v->frac; if (ch == 1) for (int i = 0; i < MIX_BLOCK; i++) { const int16_t* q = a + (f >> 16); const int x = q[0] + ((q[1] - q[0]) * (int)((f & 0xffff) >> 2) >> 14); o[2 * i] += x * (gl >> 8) >> 14; o[2 * i + 1] += x * (gr >> 8) >> 14; f += step; gl += dl; gr += dr; }
            else for (int i = 0; i < MIX_BLOCK; i++) { const int k = f >> 16, w = (int)((f & 0xffff) >> 2); o[2 * i] += (a[k] + ((a[k + 1] - a[k]) * w >> 14)) * (gl >> 8) >> 14; o[2 * i + 1] += (b[k] + ((b[k + 1] - b[k]) * w >> 14)) * (gr >> 8) >> 14; f += step; gl += dl; gr += dr; } }
    }
    v->frac = (uint32_t)((v->frac + (uint64_t)step * MIX_BLOCK) & 0xffff); for (int e = 0; e < 2; e++) v->h[e][0] = (ch == 2 ? g_t[e] : a)[adv], v->h[e][1] = (ch == 2 ? g_t[e] : a)[adv + 1];
}
/* ---- songs ---- */
#define PIECE 32768 /* bytes: 0.74 s of stereo */
typedef struct { char want[160]; volatile int asked, on; int loop, end, ended; float volume, now, to, rate; FILE* f; snd_song h; long read; uint8_t* piece[2]; volatile int have[2]; int using, at; dec d; } deck;
static deck g_deck[2]; static int g_cur; static float g_duck = 1, g_duck_to = 1, g_duck_rate;
void snd_pump(void) {
    for (int i = 0; i < 2; i++) { deck* k = &g_deck[i]; const int asked = __atomic_load_n(&k->asked, __ATOMIC_ACQUIRE);
        if (asked == 1) { if (k->f) fclose(k->f); k->f = fopen(k->want, "rb"); if (!k->f || fread(&k->h, sizeof k->h, 1, k->f) != 1 || k->h.magic != SND_SONG) { if (k->f) fclose(k->f); k->f = NULL; k->ended = 1; __atomic_store_n(&k->asked, 0, __ATOMIC_RELEASE); continue; }
            for (int j = 0; j < 2; j++) { if (!k->piece[j]) k->piece[j] = malloc(PIECE); k->have[j] = 0; } if (!k->piece[0] || !k->piece[1]) { k->ended = 1; __atomic_store_n(&k->asked, 0, __ATOMIC_RELEASE); continue; } k->read = 0; k->using = k->at = 0; rewind_(&k->d, k->h.first, k->h.index); __atomic_store_n(&k->asked, 2, __ATOMIC_RELEASE); }
        if (k->asked == 2 && k->f) for (int j = 0; j < 2; j++) { const int b = (k->using + j) & 1; if (__atomic_load_n(&k->have[b], __ATOMIC_ACQUIRE)) continue; const long all = k->h.channels == 2 ? k->h.frames : (k->h.frames + 1) / 2; long n = all - k->read; if (n > PIECE) n = PIECE; if (n <= 0) break; n = fread(k->piece[b], 1, n, k->f); if (n <= 0) { k->read = all; break; } k->read += n; if (k->read >= all && k->loop) { k->read = 0; fseek(k->f, sizeof k->h, SEEK_SET); } __atomic_store_n(&k->have[b], (int)n, __ATOMIC_RELEASE); }
    }
}
static float g_music = 1; void mus_volume(float v) { g_music = v; }
static void deck_mix(deck* k) {
    if (k->asked != 2 || !k->on) return; const float all = k->volume * g_duck * g_music, was = k->now * all; const float d = k->rate * MIX_BLOCK / MIX_RATE; if (k->now < k->to) { k->now += d; if (k->now > k->to) k->now = k->to; } else if (k->now > k->to) { k->now -= d; if (k->now < k->to) k->now = k->to; }
    int n = MIX_BLOCK, o = 0; const int ch = k->h.channels;
    while (n > 0) { const int b = k->using & 1, have = __atomic_load_n(&k->have[b], __ATOMIC_ACQUIRE) * (ch == 2 ? 1 : 2); if (!have) { if (k->d.at >= k->h.frames && !k->loop) k->ended = 1; break; } int c = have - k->at; if (c > n) c = n; const int left = k->h.frames - k->d.at; if (c > left) c = left;
        if (c > 0) { decode(&k->d, k->piece[b], k->at, c, ch, g_t[0] + o, g_t[1] + o); if (ch == 1) memcpy(g_t[1] + o, g_t[0] + o, 2 * c); k->d.at += c; k->at += c; o += c; n -= c; }
        if (k->d.at >= k->h.frames && k->loop) rewind_(&k->d, k->h.first, k->h.index), k->at = have; if (k->at >= have) { k->at = 0; k->using++; __atomic_store_n(&k->have[b], 0, __ATOMIC_RELEASE); } else if (c <= 0) { k->ended = 1; break; } }
    int g = (int)(was * 16384 * 256); const int dg = ((int)(k->now * all * 16384 * 256) - g) / MIX_BLOCK; for (int i = 0; i < o; i++) { g_sum[2 * i] += g_t[0][i] * (g >> 8) >> 14; g_sum[2 * i + 1] += g_t[1][i] * (g >> 8) >> 14; g += dg; }
    if (k->ended || (k->now <= 0 && k->to <= 0)) k->on = 0;
}
void mus_play(const char* path, float volume, float in, int loop) {
    if (g_deck[g_cur].on) { g_deck[g_cur].to = 0; if (g_deck[g_cur].rate < 1) g_deck[g_cur].rate = 100; } g_cur ^= 1; deck* k = &g_deck[g_cur]; k->on = 0; snprintf(k->want, sizeof k->want, "%s", path); k->loop = loop; k->volume = volume; k->now = in > 0.01f ? 0 : 1; k->to = 1; k->rate = in > 0.01f ? 1 / in : 100; k->ended = 0; __atomic_store_n(&k->asked, 1, __ATOMIC_RELEASE); __atomic_store_n(&k->on, 1, __ATOMIC_RELEASE);
}
void mus_stop(float fade) { deck* k = &g_deck[g_cur]; k->to = 0; k->rate = fade > 0.01f ? 1 / fade : 100; }
void mus_duck(float to, float s) { g_duck_to = to; g_duck_rate = s > 0 ? 1 / s : 100; }
int mus_playing(void) { const deck* k = &g_deck[g_cur]; return k->on && !k->ended; }
/* ---- all of it ---- */
void snd_render(int16_t* out) {
    static int first = 1; if (first) { first = 0; tables(); } memset(g_sum, 0, sizeof g_sum); uint32_t n = 0; const int held = g_held;
    for (int i = 0; i < MIX_VOICES; i++) { voice* v = &g_v[i]; if (!__atomic_load_n(&v->on, __ATOMIC_ACQUIRE)) continue; lock(); const voice c = *v; v->fresh = 0; unlock(); if (held && c.game && !c.stop) { if (c.fresh) v->fresh = 1; continue; }
        voice_mix(v, &c); n++; if ((c.stop && v->left < 0) || (!c.loop && v->d.at >= c.s->frames + 2)) { lock(); if (v->gen == c.gen) v->on = 0; unlock(); } }
    if (n > snd_most) snd_most = n; for (int i = 0; i < 2; i++) deck_mix(&g_deck[i]);
    const float d = g_duck_rate * MIX_BLOCK / MIX_RATE; if (g_duck < g_duck_to) g_duck = fminf(g_duck + d, g_duck_to); else if (g_duck > g_duck_to) g_duck = fmaxf(g_duck - d, g_duck_to);
    for (int i = 0; i < 2 * MIX_BLOCK; i++) { int v = g_sum[i]; if (v > 24000 || v < -24000) { const int x = (v < 0 ? -v : v) - 24000, w = 24000 + (int)((int64_t)x * 8767 / (x + 8767)); snd_over += x > 8767; v = v < 0 ? -w : w; } out[i] = v; } /* the loudest peaks are rounded, not cut off */
}
int snd_play(const snd_sample* s, const uint8_t* data, float l, float r, float pitch, int loop, int game, snd_filter f) {
    if (!s || !data || s->frames <= 0) return 0; static int gen; int got = 0; lock();
    for (int i = 0; i < MIX_VOICES && !got; i++) { voice* v = &g_v[i]; if (v->on) continue; v->gen = ++gen & 0xffffff; v->s = s; v->data = data; v->l = l; v->r = r; v->pitch = pitch; v->loop = loop; v->game = game; v->f = f; v->stop = 0; v->fresh = 1; got = v->gen << 6 | i; __atomic_store_n(&v->on, 1, __ATOMIC_RELEASE); }
    unlock(); return got;
}
static voice* of(int h) { voice* v = &g_v[h & 63]; return h > 0 && (h & 63) < MIX_VOICES && v->on && v->gen == h >> 6 ? v : NULL; }
void snd_set(int h, float l, float r, float pitch, snd_filter f) { lock(); voice* v = of(h); if (v && !v->stop) { v->l = l; v->r = r; v->pitch = pitch; v->f = f; } unlock(); }
int snd_playing(int h) { lock(); const voice* v = of(h); const int on = v && !v->stop; unlock(); return on; }
void snd_stop(int h, float fade) { lock(); voice* v = of(h); if (v && !v->stop) { v->stop = 1; v->fade = fade; if (v->fresh) v->on = 0; } unlock(); }
void snd_hold(int held) { g_held = held; }
#ifdef __vita__
static int out_thread(SceSize n, void* a) {
    static int16_t b[2][MIX_BLOCK * 2] __attribute__((aligned(64))); const int port = *(int*)a;
    for (int i = 0;; i ^= 1) { const uint32_t t = (uint32_t)sceKernelGetProcessTimeWide(); snd_render(b[i]); const uint32_t us = (uint32_t)sceKernelGetProcessTimeWide() - t; snd_us += us; snd_blocks++; if (us > snd_worst) snd_worst = us; sceAudioOutOutput(port, b[i]); }
    return 0;
}
static int read_thread(SceSize n, void* a) { for (;;) { snd_pump(); sceKernelDelayThread(30000); } return 0; }
int snd_start(void) {
    static int port = -1; if (port >= 0) return 1; port = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_BGM, MIX_BLOCK, MIX_RATE, SCE_AUDIO_OUT_MODE_STEREO); if (port < 0) return 0;
    const SceUID t = sceKernelCreateThread("sound", out_thread, 0x40, 0x4000, 0, SCE_KERNEL_CPU_MASK_USER_2, NULL), r = sceKernelCreateThread("songs", read_thread, 0x10000100 + 10, 0x4000, 0, SCE_KERNEL_CPU_MASK_USER_2, NULL); if (t < 0 || r < 0) return 0;
    sceKernelStartThread(r, 0, NULL); return sceKernelStartThread(t, sizeof port, &port) >= 0;
}
#else
int snd_start(void) { return 0; }
#endif
