#include "events.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __vita__
#include <psp2/kernel/sysmem.h>
#include <malloc.h>
extern int _newlib_heap_size_user;
/* the samples live in the 26 MB that lie apart from the game's own memory; what does not fit there comes from the heap */
int sound_in_heap; static void* memory(size_t n) {
    static uint8_t* at; static size_t left; static int full; if (sound_in_heap) return mallinfo().uordblks + n + (7u << 20) > (size_t)_newlib_heap_size_user ? NULL : malloc(n); if (n > left && !full) { const size_t z = (n > (4u << 20) ? n : 4u << 20) + 0xfffff & ~0xfffffu; void* b = NULL; const SceUID id = sceKernelAllocMemBlock("sounds", SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_RW, z, NULL); if (id >= 0 && sceKernelGetMemBlockBase(id, &b) >= 0) at = b, left = z; else full = 1; }
    if (n > left) return mallinfo().uordblks + n + (10u << 20) > (size_t)_newlib_heap_size_user ? NULL : malloc(n); /* the race needs the rest: rather a sound less */ void* p = at; n = n + 63 & ~(size_t)63; if (n > left) n = left; at += n; left -= n; return p;
}
#else
#define memory malloc
int sound_in_heap;
#endif
struct snd_bank { snd_head h; const snd_event* e; const snd_layer* l; const snd_inst* i; const snd_env* v; const snd_point* p; const snd_param* a; const snd_def* d; const snd_wave* w; const snd_sample* s; const uint8_t** data; int* turn; snd_bank* next; void* own; size_t size; };
typedef struct { int voice; float gain, pitch; } hit;
struct ev_slot { uint8_t active, fired, n; int seq, last, bag; float timer; hit v[4]; };
static snd_bank* g_banks; static ev* g_evs; static unsigned g_bytes; int ev_live, ev_held;
float ev_ears[3], ev_volume[CHANNELS] = {1, 1, 1, 0.6f, 0.75f, 1, 1, 1, 1, 1}, ev_mix[CHANNELS] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 1}; static float g_right[3] = {1, 0, 0};
static uint32_t g_seed = 0x2545f491; float ev_rand(void) { g_seed ^= g_seed << 13; g_seed ^= g_seed >> 17; g_seed ^= g_seed << 5; return (g_seed >> 8) / 16777216.0f; }
static float between(float a, float b) { return a + ev_rand() * (b - a); } static float unit(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
unsigned ev_bytes(void) { return g_bytes; }
snd_bank* ev_load(const char* path, int (*wanted)(const char*)) {
    FILE* f = fopen(path, "rb"); if (!f) return NULL; snd_head h; if (fread(&h, sizeof h, 1, f) != 1 || h.magic != SND_MAGIC) { fclose(f); return NULL; }
    const uint32_t n[9] = {h.events, h.layers, h.insts, h.envs, h.points, h.params, h.defs, h.waves, h.samples}; static const uint8_t z[9] = {sizeof(snd_event), sizeof(snd_layer), sizeof(snd_inst), sizeof(snd_env), sizeof(snd_point), sizeof(snd_param), sizeof(snd_def), sizeof(snd_wave), sizeof(snd_sample)};
    size_t all = 0; for (int i = 0; i < 9; i++) all += n[i] * z[i]; snd_bank* b = calloc(1, sizeof *b + all + h.samples * sizeof(void*) + h.defs * 4); if (!b) { fclose(f); return NULL; } b->h = h; b->data = (const uint8_t**)(b + 1); uint8_t* t = (uint8_t*)(b->data + h.samples); if (fread(t, 1, all, f) != all) { free(b); fclose(f); return NULL; }
    const void** to[9] = {(const void**)&b->e, (const void**)&b->l, (const void**)&b->i, (const void**)&b->v, (const void**)&b->p, (const void**)&b->a, (const void**)&b->d, (const void**)&b->w, (const void**)&b->s}; for (int i = 0; i < 9; i++) { *to[i] = t; t += n[i] * z[i]; } b->turn = (int*)t;
    uint8_t* keep = calloc(h.samples + 1, 1); for (uint32_t i = 0; keep && i < h.events; i++) { if (wanted && !wanted(b->e[i].path)) continue; for (int l = 0; l < b->e[i].nlayers; l++) { const snd_layer* y = &b->l[b->e[i].layer + l]; for (int k = 0; k < y->ninsts; k++) { const snd_def* d = &b->d[b->i[y->inst + k].def]; for (int w = 0; w < d->nwaves; w++) if (b->w[d->wave + w].sample >= 0) keep[b->w[d->wave + w].sample] = 1; } } }
    size_t room = 0, at = 0; for (uint32_t i = 0; i < h.samples; i++) if (keep[i]) room += (b->s[i].channels == 2 ? b->s[i].frames : (b->s[i].frames + 1) / 2) + 3 & ~3; uint8_t* d = memory(room + 4); const long base = sizeof h + all;
    for (uint32_t i = 0; d && i < h.samples; i++) if (keep[i]) { const size_t q = (b->s[i].channels == 2 ? b->s[i].frames : (b->s[i].frames + 1) / 2) + 3 & ~3; fseek(f, base + b->s[i].at, SEEK_SET); fread(d + at, 1, q, f); b->data[i] = d + at - b->s[i].at; at += q; } /* the mixer adds the sample's own place */
    free(keep); fclose(f); b->own = sound_in_heap ? d : NULL; b->size = room + all; g_bytes += room + all; b->next = g_banks; g_banks = b; return b;
}
/* the banks loaded since `mark` (ev_mark) go again; nothing may be sounding */
void* ev_mark(void) { return g_banks; }
void ev_drop(void* mark) { while (g_banks && g_banks != mark) { snd_bank* b = g_banks; g_banks = b->next; g_bytes -= b->size; for (ev* e = g_evs; e; e = e->next) if (e->ref.b == b) memset(&e->ref, 0, sizeof e->ref); free(b->own); free(b); } }
ev_ref ev_find(const char* path) { if (path && *path) for (const snd_bank* b = g_banks; b; b = b->next) { const size_t n = strlen(b->h.name); if (strncmp(b->h.name, path, n) || path[n] != '/') continue; for (uint32_t i = 0; i < b->h.events; i++) if (!strcmp(b->e[i].path, path)) return (ev_ref){b, &b->e[i]}; } return (ev_ref){0}; }
void ev_listener(const float at[3], const float right[3]) { memcpy(ev_ears, at, 12); memcpy(g_right, right, 12); }
static float distance(const float a[3]) { const float x = a[0] - ev_ears[0], y = a[1] - ev_ears[1], z = a[2] - ev_ears[2]; return sqrtf(x * x + y * y + z * z); }
static float rolloff(const ev* e, const snd_event* d) { if (!d->is3d) return 1; const float mn = e->max > 0 ? e->min : d->min, mx = fmaxf(e->max > 0 ? e->max : d->max, mn + 0.01f), x = distance(e->at); return x <= mn ? 1 : x >= mx ? 0 : 1 - (x - mn) / (mx - mn); }
static void slot_stop(ev_slot* s, float fade) { for (int i = 0; i < s->n; i++) snd_stop(s->v[i].voice, fade); s->n = 0; }
void ev_cut(ev* e) { if (!e->playing) return; for (int i = 0; i < e->nslots; i++) slot_stop(&e->slots[i], 0); e->playing = e->stopping = 0; }
void ev_cut_all(void) { for (ev* e = g_evs; e; e = e->next) ev_cut(e); }
static float norm(const ev* e, int p) { if (p < 0 || p >= 8) return 0; const snd_param* a = &e->ref.b->a[e->ref.e->param + p]; return a->max > a->min ? unit((e->param[p] - a->min) / (a->max - a->min)) : 0; }
static float curve(const snd_bank* b, const snd_env* v, float x) {
    const snd_point* p = &b->p[v->point]; const int n = v->npoints; if (!n) return 1; if (x <= p[0].x) return p[0].y;
    for (int i = 1; i < n; i++) { if (x > p[i].x) continue; float t = p[i].x > p[i - 1].x ? (x - p[i - 1].x) / (p[i].x - p[i - 1].x) : 1; if (p[i].shape == 1) t = t * t * (3 - 2 * t); return p[i - 1].y + (p[i].y - p[i - 1].y) * t; } return p[n - 1].y;
}
void ev_play(ev* e, ev_ref r, const float at[3]) {
    if (!r.e) { ev_cut(e); return; } const snd_event* d = r.e; if (at) memcpy(e->at, at, 12);
    /* an event that may play once: the new start takes over */
    if (d->most == 1) for (ev* o = g_evs; o; o = o->next) if (o != e && o->playing && o->ref.e == d) ev_cut(o);
    if (d->most > 0 && d->behaviour >= 4) { int live = 0; for (ev* o = g_evs; o; o = o->next) live += o != e && o->playing && o->ref.e == d; if (live >= d->most) { ev_cut(e); return; } }
    ev_cut(e); int n = 0; for (int l = 0; l < d->nlayers; l++) n += r.b->l[d->layer + l].ninsts;
    if (e->ref.e != d) { ev_slot* s = realloc(e->slots, (n + 1) * sizeof *s); if (!s) return; e->slots = s; e->nslots = n; for (int i = 0; i < 8; i++) e->param[i] = i < d->nparams ? r.b->a[d->param + i].min : 0; for (int i = 0; i < n; i++) s[i].last = -1, s[i].bag = 0; e->ref = r; }
    for (int i = 0; i < n; i++) { e->slots[i].active = e->slots[i].fired = e->slots[i].n = 0; e->slots[i].seq = 0; e->slots[i].timer = 0; }
    e->playing = 1; e->stopping = e->keyed = e->ticked = 0; e->pick = -1; e->command = 1; e->gain = d->volume * (1 - between(0, d->volume_rand)); e->pitch = powf(2, d->octaves + between(-d->octaves_rand, d->octaves_rand)); e->fade = d->fade_in > 0 ? 0 : 1; e->rate = d->fade_in > 0 ? 1000.0f / d->fade_in : 0;
    if (!e->listed) { e->listed = 1; e->next = g_evs; g_evs = e; }
}
void ev_stop(ev* e) {
    if (!e->playing || e->stopping || e->keyed) return; const snd_event* d = e->ref.e; if (d->fade_out > 0) { e->stopping = 1; e->rate = -1000.0f / d->fade_out; return; }
    if (e->ticked) { int struck = 0, k = 0; for (int l = 0; l < d->nlayers; l++) { const snd_layer* y = &e->ref.b->l[d->layer + l]; for (int s = 0; s < y->ninsts; s++, k++) if (e->ref.b->i[y->inst + s].loop) { slot_stop(&e->slots[k], 0.01f); e->slots[k].active = 0; } else struck |= e->slots[k].n; } if (struck) { e->keyed = 1; return; } }
    ev_cut(e);
}
void ev_param(ev* e, const char* name, float v) { if (!e->ref.e) return; for (int i = 0; i < e->ref.e->nparams && i < 8; i++) if (!strcmp(e->ref.b->a[e->ref.e->param + i].name, name)) e->param[i] = v; }
float ev_param_max(ev_ref r, const char* name) { for (int i = 0; r.e && i < r.e->nparams; i++) if (!strcmp(r.b->a[r.e->param + i].name, name)) return r.b->a[r.e->param + i].max; return 0; }
void ev_first_param(ev* e, float v) { if (e->ref.e && e->ref.e->nparams) e->param[0] = v; }
void ev_move(ev* e, const float at[3]) { memcpy(e->at, at, 12); }
static int with_game(int channel) { return channel != CH_UI && channel != CH_MUSIC && channel != CH_VOICE && channel != CH_GLOBAL; }
static int g_rotation[4];
static int pick(ev* e, ev_slot* s, const snd_def* d) {
    const int n = d->nwaves; if (n <= 1) return 0; const snd_wave* w = &e->ref.b->w[d->wave];
    switch (d->mode) {
    case PICK_RESTART: return s->seq++ % n;
    case PICK_SEQUENTIAL: return e->ref.b->turn[d - e->ref.b->d]++ % n;
    case PICK_PROGRAMMER: { if (e->kind > 0) { if (e->pick >= 0 && e->pick < n) return e->pick; int* c = &g_rotation[e->kind - 1 & 3]; if (++*c >= n) *c = 0; return e->pick = *c; } return e->pick = (int)(ev_rand() * n) % n; } /* the crowds take turns through theirs */
    case PICK_SHUFFLE: case PICK_SHUFFLE_ALL: if (n <= 30) { if (!(s->bag & (1 << n) - 1)) s->bag = (1 << n) - 1; int k = (int)(ev_rand() * __builtin_popcount(s->bag)); for (int i = 0; i < n; i++) if (s->bag >> i & 1 && !k--) { s->bag &= ~(1 << i); return i; } } /* fall through */
    default: { float all = 0; for (int i = 0; i < n; i++) if (d->mode != PICK_NO_REPEAT || i != s->last) all += w[i].weight; float r = ev_rand() * all; for (int i = 0; i < n; i++) { if (d->mode == PICK_NO_REPEAT && i == s->last) continue; if ((r -= w[i].weight) <= 0) return s->last = i; } return s->last = (s->last + 1) % n; } }
}
typedef struct { float gain, pitch, left, right; snd_filter f; int channel; } now;
static void strike(ev* e, ev_slot* s, const snd_def* d, const snd_inst* in, const now* m, int loop) {
    if (!d->nwaves || s->n == 4 || (!loop && m->gain < 1e-4f && e->loud * e->heard < 1e-4f)) return; const int w = e->ref.b->w[d->wave + pick(e, s, d)].sample; if (w < 0 || !e->ref.b->data[w]) return;
    hit h = {0, d->volume * between(fminf(d->volume_least, 1), 1), powf(2, d->octaves + between(-d->octaves_rand, d->octaves_rand))}; const float g = fminf(m->gain * h.gain, 1);
    h.voice = snd_play(&e->ref.b->s[w], e->ref.b->data[w], g * m->left, g * m->right, m->pitch * h.pitch, loop, with_game(m->channel), m->f); if (h.voice) s->v[s->n++] = h;
}
static float pause_(const snd_def* d, float spawn) { return between(d->spawn_min, d->spawn_max) / 1000 / fmaxf(spawn, 0.01f); }
void ev_tick(float time) {
    /* of an event that is on more often than it may, only the loudest are heard */
    for (ev* e = g_evs; e; e = e->next) { e->quiet = 0; if (e->playing) e->loud = e->gain * e->command * e->fade * rolloff(e, e->ref.e); }
    for (ev* e = g_evs; e; e = e->next) if (e->playing && e->ref.e->most > 0) { int louder = 0; for (ev* o = g_evs; o; o = o->next) louder += o != e && o->playing && o->ref.e == e->ref.e && (o->loud > e->loud || (o->loud == e->loud && o < e)); e->quiet = louder >= e->ref.e->most; }
    ev_live = 0;
    for (ev* e = g_evs; e; e = e->next) {
        if (!e->playing) continue; ev_live++; const int channel = e->channel ? e->channel - 1 : e->ref.e->channel; const float dt = ev_held && with_game(channel) ? 0 : time; const snd_bank* b = e->ref.b; const snd_event* d = e->ref.e; const float to = !e->quiet; if (!e->ticked) e->heard = to; else if (e->heard < to) e->heard = fminf(e->heard + dt / 0.03f, 1); else if (e->heard > to) e->heard = fmaxf(e->heard - dt / 0.03f, 0); e->ticked = 1;
        if (e->rate) { e->fade = unit(e->fade + e->rate * dt); if (e->rate > 0 && e->fade >= 1) e->rate = 0; if (e->stopping && e->fade <= 0) { ev_cut(e); continue; } }
        now m = {.channel = channel}; const float gain = ev_volume[channel] * ev_mix[channel] * e->loud * e->heard;
        m.left = m.right = 1; if (d->is3d) { const float x = distance(e->at), p = x > 0.01f ? ((e->at[0] - ev_ears[0]) * g_right[0] + (e->at[1] - ev_ears[1]) * g_right[1] + (e->at[2] - ev_ears[2]) * g_right[2]) / x : 0; m.left = sqrtf(0.5f * unit((1 - p) / 2) * 2); m.right = sqrtf(0.5f * unit((1 + p) / 2) * 2); }
        int any = 0, k = 0;
        for (int l = 0; l < d->nlayers; l++) { const snd_layer* y = &b->l[d->layer + l]; const float v = norm(e, y->param); float vol = 1, oct = 0, spawn = 1; memset(&m.f, 0, sizeof m.f);
            for (int i = 0; i < y->nenvs; i++) { const snd_env* n = &b->v[y->env + i]; const float c = curve(b, n, norm(e, n->param >= 0 ? n->param : y->param)); if (n->kind == ENV_VOLUME) vol *= c; else if (n->kind == ENV_PITCH) oct += 4 * (2 * c - 1); else if (n->kind == ENV_SPAWN) spawn *= (expf(5.78652f * c) - 1) * 0.3078f; else { const float u = n->log && n->min > 0 ? n->min * powf(n->max / n->min, c) : n->min + c * (n->max - n->min); if (n->kind == ENV_LOWPASS) m.f.low = u < 16000 ? u : 0; else if (n->kind == ENV_HIGHPASS) m.f.high = u > 20 ? u : 0; else m.f.bend = u > 0.001f ? u : 0; }}
            for (int s = 0; s < y->ninsts; s++, k++) { const snd_inst* in = &b->i[y->inst + s]; ev_slot* o = &e->slots[k]; const snd_def* q = &b->d[in->def];
                const int inside = y->param < 0 || (v >= in->start - 1e-6f && v <= in->start + in->length + 1e-6f); float range = 1; if (y->param >= 0 && inside) { if (in->fade_in > 0) range *= unit((v - in->start) / in->fade_in); if (in->fade_out > 0) range *= unit((in->start + in->length - v) / in->fade_out); }
                if (inside && !o->active) o->active = 1, o->fired = 0, o->timer = 0; if (!inside && o->active) { o->active = 0; if (in->loop) slot_stop(o, 0.01f); }
                const int spawns = !in->loop && q->spawn_max > 0; m.gain = gain * in->gain * range * vol; m.pitch = e->pitch * (oct ? powf(2, oct) : 1);
                for (int i = o->n - 1; i >= 0; i--) if (!snd_playing(o->v[i].voice)) o->v[i] = o->v[--o->n]; else { const float g = fminf(m.gain * o->v[i].gain, 1); snd_set(o->v[i].voice, g * m.left, g * m.right, m.pitch * o->v[i].pitch, m.f); }
                if (o->active && !e->stopping && !e->keyed) {
                    if (in->loop) { if (!o->n) strike(e, o, q, in, &m, q->nwaves == 1); }
                    else if (!o->fired) { o->fired = 1; strike(e, o, q, in, &m, 0); o->timer = spawns ? pause_(q, spawn) : 0; }
                    else if (spawns && (o->timer -= dt) <= 0) { if (o->n < q->most) strike(e, o, q, in, &m, 0); o->timer = pause_(q, spawn); } }
                any |= o->n > 0 || (in->loop && o->active && !e->keyed) || (spawns && o->active && !e->keyed); } }
        if (!any && !e->stopping) e->playing = 0;
    }
}
#ifndef __vita__
void ev_tell(void) { for (ev* e = g_evs; e; e = e->next) { int n = 0; for (int i = 0; e->playing && i < e->nslots; i++) n += e->slots[i].n; if (e->playing) printf("  %d voices, %s%s, loud %.3f\n", n, e->ref.e->path, e->quiet ? " (unheard)" : "", e->loud * rolloff(e, e->ref.e)); } }
#endif
