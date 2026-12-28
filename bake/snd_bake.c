/* snd_bake <out dir> common | songs | song <BANK>... | level <LEVEL>...: Reflex's sounds for the Vita, see sound/snd_pack.h. Needs ffmpeg (decodes the game's MPEG samples). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <process.h>
#else
#include <spawn.h>
#include <sys/wait.h>
extern char** environ;
#endif
#include "fmt_db.h"
#include "fmt_scene.h"
#include "bank.h"
#include "../sound/snd_pack.h"
SND_TABLES
static fmt_install* g_in; static const char* g_out;
#define die(...) do { printf(__VA_ARGS__); puts(""); exit(1); } while (0)
static void lower(char* s) { for (; *s; s++) if (*s >= 'A' && *s <= 'Z') *s += 32; }
/* ---- samples ---- */
/* the first 529 samples a decoder gives are its own delay (MPEG layer III); the bank says how many follow */
/* loop: a sample that is one with its own beginning: what the decoder still owes at the end comes from its first frame again, so the second of three rounds is kept */
typedef struct { const uint8_t* raw; size_t n; int frames, ch, rate, to, loop, start, got, ask; int16_t* pcm; } take; /* ask: ffmpeg has it to do; got, pcm: what came of it, for the caller to free */
static int g_wrapped, g_unwrapped;
static void aside(char* out, size_t max, int i, const char* kind) { const char* d = getenv("TMPDIR"); if (!d) d = getenv("TEMP"); snprintf(out, max, "%s/.reflex-%d-%d.%s", d ? d : g_out, (int)getpid(), i, kind); }
static int run(char** v) {
#ifdef _WIN32
    static char q[2048][600]; static char* w[2049]; int k = 0; for (; v[k] && k < 2048; k++) { snprintf(q[k], 600, strchr(v[k], ' ') ? "\"%s\"" : "%s", v[k]); w[k] = q[k]; } w[k] = NULL; return (int)_spawnvp(_P_WAIT, v[0], (const char* const*)w); /* it joins them with spaces and no more */
#else
    pid_t p; int st = 1; return posix_spawnp(&p, v[0], NULL, NULL, v, environ) || waitpid(p, &st, 0) < 0 ? 1 : st;
#endif
}
/* all of them with as few starts of ffmpeg as there can be: a start takes longer than most samples */
static void decode(take* t, int n) {
    enum { MOST = 40 }; int at[MOST];
    for (int i = 0, m = 0; i <= n; i++) {
        if (i < n) { take* k = &t[i]; k->ask = 0; k->pcm = NULL; k->got = 0; k->start = 529; uint8_t* clean = malloc(k->n + 1); int r, c, whole = 0; const size_t len = mpeg_clean(k->raw, k->n, clean, &r, &c);
            for (size_t q = 0; q < len;) { int r2, c2; const size_t z = mpeg_frame(clean + q, len - q, &r2, &c2); if (!z) break; whole += r2 < 32000 ? 576 : 1152; q += z; }
            if (k->loop && whole != k->frames) { k->loop = 0; g_unwrapped++; } if (k->loop) k->start += k->frames, g_wrapped++;
            if (len && whole <= 1152) { printf("  one empty frame for %d samples: silence\n", k->frames); k->got = k->frames; k->pcm = calloc(k->frames + 1, 2 * k->ch); } /* the encoder's own frame alone */
            else if (len) { if (r != k->rate || c != k->ch) printf("  stream %d Hz %d, bank %d Hz %d\n", r, c, k->rate, k->ch); char a[512]; aside(a, sizeof a, m, "mp3"); FILE* f = fopen(a, "wb"); if (!f) die("cannot write %s", a); for (int q = 0; q < (k->loop ? 3 : 1); q++) fwrite(clean, 1, len, f); if (fclose(f)) die("no room for %s", a); k->ask = 1; at[m++] = i; }
            free(clean); if (m < MOST && i < n - 1) continue; }
        if (!m) continue;
        static char text[MOST][4][512]; char* v[MOST * 14 + 8]; int c = 0; v[c++] = "ffmpeg"; v[c++] = "-v"; v[c++] = "error"; v[c++] = "-nostdin"; v[c++] = "-y";
        for (int q = 0; q < m; q++) { aside(text[q][0], 512, q, "mp3"); v[c++] = "-f"; v[c++] = "mp3"; v[c++] = "-i"; v[c++] = text[q][0]; }
        for (int q = 0; q < m; q++) { const take* k = &t[at[q]]; char more[64] = ""; if (k->to && k->to != k->rate) snprintf(more, sizeof more, ",aresample=%d", k->to); aside(text[q][1], 512, q, "raw"); snprintf(text[q][2], 512, "%d:a", q); snprintf(text[q][3], 512, "atrim=start_sample=%d:end_sample=%d%s", k->start, k->start + k->frames, more);
            v[c++] = "-map"; v[c++] = text[q][2]; v[c++] = "-af"; v[c++] = text[q][3]; v[c++] = "-f"; v[c++] = "s16le"; v[c++] = text[q][1]; }
        v[c] = NULL; fflush(stdout); const int bad = run(v);
        for (int q = 0; q < m; q++) { take* k = &t[at[q]]; unlink(text[q][0]); FILE* f = bad ? NULL : fopen(text[q][1], "rb"); if (!f) { unlink(text[q][1]); continue; } if (k->to && k->to != k->rate) k->frames = (int)((int64_t)k->frames * k->to / k->rate);
            k->pcm = calloc(k->frames + 1, 2 * k->ch); k->got = (int)fread(k->pcm, 2 * k->ch, k->frames, f); fclose(f); unlink(text[q][1]); if (k->got < k->frames - 1200) printf("  short: %d of %d\n", k->got, k->frames); k->got = k->frames; }
        if (bad) die("ffmpeg"); m = 0;
    }
}
static int step(int* pred, int* idx, int want) {
    const int s = snd_steps[*idx]; int d = want - *pred, q = 0; if (d < 0) q = 8, d = -d; int m = d * 4 / s; if (m > 7) m = 7; q |= m;
    int v = s >> 3; if (q & 4) v += s; if (q & 2) v += s >> 1; if (q & 1) v += s >> 2; *pred += q & 8 ? -v : v; if (*pred > 32767) *pred = 32767; if (*pred < -32768) *pred = -32768;
    *idx += snd_moves[q]; if (*idx < 0) *idx = 0; if (*idx > 88) *idx = 88; return q;
}
static double g_sig, g_err;
static size_t encode(const int16_t* p, int frames, int ch, int16_t first[2], uint8_t index[2], uint8_t* out) {
    const size_t bytes = ch == 2 ? frames : (frames + 1) / 2; memset(out, 0, bytes);
    for (int c = 0; c < ch; c++) {
        int best = 0; double least = 1e30; for (int i = 0; i < 89; i++) { int a = p[c], x = i; double e = 0; for (int k = 0; k < frames && k < 64; k++) { step(&a, &x, p[k * ch + c]); e += pow(a - p[k * ch + c], 2); } if (e < least) least = e, best = i; }
        int a = p[c], x = best; first[c] = p[c]; index[c] = best;
        for (int k = 0; k < frames; k++) { const int q = step(&a, &x, p[k * ch + c]); g_sig += pow(p[k * ch + c], 2); g_err += pow(a - p[k * ch + c], 2); if (ch == 2) out[k] |= q << 4 * c; else out[k / 2] |= q << 4 * (k & 1); }
    }
    return bytes;
}
/* ---- a project ---- */
static int channel_of(const char* db, const char* n, const char* group) {
    const size_t z = strlen(n); const int voice = z > 4 && !strcasecmp(n + z - 4, "_ENG");
    if (!strcmp(db, "VehicleEngineAudio")) return CH_ENGINE; if (!strcmp(db, "CrowdSoundProjects")) return CH_CROWD; if (!strcmp(db, "Music")) return CH_MUSIC; if (!strcmp(db, "UIAudio")) return voice ? CH_VOICE : CH_UI;
    if (voice) return CH_VOICE; if (!strncasecmp(n, "SCENARIOS_", 10)) return CH_SCENARIO; if (strcasestr(n, "DriveOn") || !strcasecmp(n, "DRIVE_ON")) return !strncasecmp(group, "Skid", 4) ? CH_SKID : CH_DRIVEON;
    return CH_EFFECTS;
}
static int dsp_kind(const char* n, uint32_t p, float* lo, float* hi) {
    if (!strncmp(n, "FMOD Lowpass", 12) && !p) { *lo = 10; *hi = 22000; return ENV_LOWPASS; } if (!strcmp(n, "FMOD Highpass") && !p) { *lo = 1; *hi = 22000; return ENV_HIGHPASS; }
    if (!strcmp(n, "FMOD Distortion") && !p) { *lo = 0; *hi = 1; return ENV_DISTORTION; } return -1;
}
static void stem(const char* s, char* out) { const char* q = strrchr(s, '/'); if (!q) q = strrchr(s, '\\'); snprintf(out, 64, "%s", q ? q + 1 : s); char* d = strrchr(out, '.'); if (d && d > out && d[1]) *d = 0; lower(out); }
typedef struct { void* p; int n, cap; size_t z; } list;
static void* add(list* l) { if (l->n == l->cap) { l->cap = l->cap ? l->cap * 2 : 64; l->p = realloc(l->p, l->cap * l->z); } void* q = (char*)l->p + l->n++ * l->z; memset(q, 0, l->z); return q; }
static uint64_t hash(uint64_t h, const void* p, size_t n) { for (size_t i = 0; i < n; i++) h = (h ^ ((const uint8_t*)p)[i]) * 1099511628211ull; return h; }
/* writes the project (once, by its contents) and gives its file's name; its banks are in the same package, else in the same database */
static int project(const char* db, const fmt_package* pk, const char* asset, char file[64]) {
    fmt_buf b = {0}; const fmt_asset* a = fmt_package_find(pk, asset, "sound"); if (!a || fmt_install_read(g_in, a, &b)) return 0;
    fev* f = fev_parse(b.data, b.size); if (!f) { printf("%s/%s: not a project of the known kind\n", db, asset); fmt_buf_free(&b); return 0; }
    struct { char name[64]; fmt_buf b; fsb k; } bank[8]; int nbank = 0; uint64_t h = hash(14695981039346656037ull, b.data, b.size);
    for (int i = 0; i < f->ndefs; i++) for (int w = 0; w < f->defs[i].nwaves; w++) { const fev_wave* q = &f->defs[i].waves[w]; if (q->index < 0) continue; int k = 0; while (k < nbank && strcmp(bank[k].name, q->bank)) k++; if (k < nbank) continue; if (k == 8) die("banks");
        memset(&bank[k], 0, sizeof bank[k]); snprintf(bank[k].name, 64, "%s", q->bank); nbank++; const fmt_asset* s = fmt_package_find(pk, q->bank, "soundbnk"); if (!s) s = fmt_db_find(fmt_install_db(g_in, db), q->bank, "soundbnk");
        if (!s || fmt_install_read(g_in, s, &bank[k].b) || !fsb_parse(bank[k].b.data, bank[k].b.size, &bank[k].k)) { printf("%s: no bank %s\n", asset, q->bank); bank[k].k.n = 0; } else h = hash(h, bank[k].b.data, bank[k].b.size); }
    snprintf(file, 64, "%s-%04x.snd", asset, (unsigned)(h ^ h >> 32) & 0xffff); char path[512]; snprintf(path, sizeof path, "%s/%s", g_out, file); struct stat st; if (!stat(path, &st)) goto done;
    { list E = {.z = sizeof(snd_event)}, L = {.z = sizeof(snd_layer)}, I = {.z = sizeof(snd_inst)}, V = {.z = sizeof(snd_env)}, P = {.z = sizeof(snd_point)}, A = {.z = sizeof(snd_param)}, D = {.z = sizeof(snd_def)}, W = {.z = sizeof(snd_wave)}, S = {.z = sizeof(snd_sample)};
      static uint8_t* data; static size_t room; size_t at = 0; int* sample_of[8]; for (int k = 0; k < nbank; k++) { sample_of[k] = malloc((bank[k].k.n + 1) * 4); for (int i = 0; i < bank[k].k.n; i++) sample_of[k][i] = -1; }
      char *used = calloc(f->ndefs + 1, 1), *looped = calloc(f->ndefs + 1, 1); for (int i = 0; i < f->nevents; i++) for (int l = 0; l < f->events[i].nlayers; l++) for (int k = 0; k < f->events[i].layers[l].ninstances; k++) { const int d = f->events[i].layers[l].instances[k].def; if (d < f->ndefs) { used[d] = 1; if (!f->events[i].layers[l].instances[k].oneshot && f->defs[d].nwaves == 1) looped[d] = 1; } }
      list T = {.z = sizeof(take)}; int *wave_of = NULL, waves = 0; for (int i = 0; i < f->ndefs; i++) waves += f->defs[i].nwaves; wave_of = malloc((waves + 1) * 4); waves = 0;
      for (int i = 0; i < f->ndefs; i++) { const fev_sounddef* s = &f->defs[i];
        for (int w = 0; w < s->nwaves; w++) { const fev_wave* q = &s->waves[w]; int* n = &wave_of[waves++]; *n = -1; if (!used[i]) continue;
            if (q->index >= 0) { int k = 0; while (strcmp(bank[k].name, q->bank)) k++; int x = q->index; char want[64], have[64]; stem(q->wave, want);
                if (x < bank[k].k.n) { stem(bank[k].k.samples[x].name, have); if (strncmp(want, have, strlen(have))) x = -1; } else x = -1;
                for (int j = 0; x < 0 && j < bank[k].k.n; j++) { stem(bank[k].k.samples[j].name, have); if (!strcmp(want, have)) x = j; }
                if (x < 0) printf("%s: no sample %s\n", asset, want); else { if (sample_of[k][x] < 0) { const fsb_sample* m = &bank[k].k.samples[x]; sample_of[k][x] = T.n; take* o = add(&T); o->raw = bank[k].k.data + m->offset; o->n = m->bytes; o->frames = m->samples; o->ch = m->channels; o->rate = m->rate; o->loop = looped[i]; } *n = sample_of[k][x]; } } } }
      take* all_of = T.p; decode(all_of, T.n); waves = 0;
      for (int i = 0; i < T.n; i++) { take* t = &all_of[i]; t->ask = -1; if (t->pcm && t->got > 0) { t->ask = S.n; snd_sample* o = add(&S); o->rate = t->rate; o->channels = t->ch; o->frames = t->got; o->at = at; if (at + t->got + 16 > room) { room = (at + t->got + 16) * 2; data = realloc(data, room); } at += encode(t->pcm, t->got, t->ch, o->first, o->index, data + at); at = (at + 3) & ~(size_t)3; } free(t->pcm); }
      for (int i = 0; i < f->ndefs; i++) { const fev_sounddef* s = &f->defs[i]; const int first = W.n;
        for (int w = 0; w < s->nwaves; w++) { const fev_wave* q = &s->waves[w]; const int z = wave_of[waves++]; if (!used[i]) continue; const int n = z < 0 ? -1 : all_of[z].ask;
            snd_wave* o = add(&W); o->sample = n; o->weight = q->weight ? q->weight : 100; }
        snd_def* d = add(&D); d->mode = s->play_mode & 7; d->most = s->most ? s->most : 1; d->spawn_min = s->spawn_min; d->spawn_max = s->spawn_max; d->volume = s->volume; d->volume_least = s->volume_random; d->octaves = 4 * s->pitch; d->octaves_rand = 4 * s->pitch_random; d->wave = first; d->nwaves = W.n - first; }
      for (int i = 0; i < f->nevents; i++) { const fev_event* s = &f->events[i]; snd_event* e = add(&E); if (snprintf(e->path, SND_PATH, "%s/%s", f->name, s->path) >= SND_PATH) die("path %s", s->path); lower(e->path);
        e->volume = s->volume; e->volume_rand = s->volume_random; e->octaves = 4 * s->pitch; e->octaves_rand = 4 * s->pitch_random; e->min = s->min; e->max = s->max; e->is3d = (s->mode & 0x10) != 0; e->most = s->max_playbacks; e->behaviour = s->behaviour; e->channel = channel_of(db, f->name, s->path); e->fade_in = s->fade_in_ms; e->fade_out = s->fade_out_ms;
        e->param = A.n; e->nparams = s->nparameters; for (int k = 0; k < s->nparameters; k++) { snd_param* p = add(&A); snprintf(p->name, 24, "%s", s->parameters[k].name); lower(p->name); p->min = s->parameters[k].min; p->max = s->parameters[k].max; }
        e->layer = L.n; e->nlayers = s->nlayers; for (int l = 0; l < s->nlayers; l++) { const fev_layer* y = &s->layers[l]; const int i0 = I.n, v0 = V.n;
            for (int k = 0; k < y->ninstances; k++) { const fev_instance* q = &y->instances[k]; snd_inst* o = add(&I); o->def = q->def; o->loop = q->oneshot == 0; o->start = q->start; o->length = q->length; o->gain = q->volume; o->fade_in = fmaxf(q->fade_in, 0); o->fade_out = fmaxf(q->fade_out, 0); }
            for (int k = 0; k < y->nenvelopes; k++) { const fev_envelope* q = &y->envelopes[k]; float lo = 0, hi = 1; int kind = q->flags & 0x1000 ? ENV_SPAWN : q->flags & 8 ? ENV_VOLUME : q->flags & 16 ? ENV_PITCH : -1;
                if (kind < 0 && !(q->flags & 0xfe0)) { const char* n = *q->dsp ? q->dsp : q->dsp_owner >= 0 && q->dsp_owner < y->nenvelopes ? y->envelopes[q->dsp_owner].dsp : ""; kind = dsp_kind(n, q->dsp_param, &lo, &hi); if (kind >= 0) printf("  filter %d in %s (%d points, %.3f..%.3f)\n", kind, e->path, q->npoints, q->npoints ? q->points[0].y : 0, q->npoints ? q->points[q->npoints - 1].y : 0); else if (*n) printf("  no %s %u\n", n, q->dsp_param); }
                if (kind < 0) continue; snd_env* o = add(&V); o->kind = kind; o->param = q->control < s->nparameters ? q->control : -1; o->log = q->log != 0; o->min = lo; o->max = hi; o->point = P.n; o->npoints = q->npoints; for (int j = 0; j < q->npoints; j++) { snd_point* z = add(&P); z->x = q->points[j].x; z->y = q->points[j].y; z->shape = q->points[j].shape; } }
            snd_layer* o = add(&L); o->param = y->control < s->nparameters ? y->control : -1; o->inst = i0; o->ninsts = I.n - i0; o->env = v0; o->nenvs = V.n - v0; } }
      snd_head H = {SND_MAGIC, E.n, L.n, I.n, V.n, P.n, A.n, D.n, W.n, S.n, at}; snprintf(H.name, sizeof H.name, "%s", f->name); lower(H.name);
      char tmp[600]; snprintf(tmp, sizeof tmp, "%s.%d", path, getpid()); FILE* o = fopen(tmp, "wb"); fwrite(&H, sizeof H, 1, o); list* all[] = {&E, &L, &I, &V, &P, &A, &D, &W, &S}; for (int i = 0; i < 9; i++) { fwrite(all[i]->p, all[i]->z, all[i]->n, o); free(all[i]->p); } fwrite(data, 1, at, o); fclose(o); rename(tmp, path);
      printf("%s: %d events, %d samples, %zu KB, noise %.1f dB\n", file, H.events, H.samples, at >> 10, 10 * log10(g_sig / (g_err + 1e-9))); g_sig = g_err = 0; if (g_unwrapped) printf("  %d loops wrapped, %d not whole frames\n", g_wrapped, g_unwrapped); g_wrapped = g_unwrapped = 0; for (int k = 0; k < nbank; k++) free(sample_of[k]); free(used); free(wave_of); free(T.p); }
done:
    for (int k = 0; k < nbank; k++) fmt_buf_free(&bank[k].b); fmt_buf_free(&b); return 1;
}
/* ---- scene values ---- */
static int prop(const fmt_bxml* d, int n, const char* name) { return n < 0 ? -1 : fmt_bxml_find_child_attr(d, n, "name", name); }
static int value(const fmt_bxml* d, int n, fmt_bxml_value* v) { if (n < 0) return 0; if (fmt_bxml_child_count(d, n) > 0) n = fmt_bxml_child(d, n, 0); return !fmt_bxml_node_value(d, n, v) && (v->kind == FMT_BX_STRING || v->count > 0); }
static float number(const fmt_bxml* d, int n, float def) { fmt_bxml_value v; if (!value(d, n, &v) || v.kind == FMT_BX_STRING) return def; return v.kind == FMT_BX_FLOAT ? fmt_bx_f32(&v, 0, 0) : fmt_bx_i32(&v, 0); }
static const char* str(const fmt_bxml* d, int n) { fmt_bxml_value v; return value(d, n, &v) && v.kind == FMT_BX_STRING ? v.str : ""; }
static const char* asset_of(const fmt_bxml* d, int n) { const int a = n < 0 ? -1 : fmt_bxml_find_child(d, n, "Asset"); const char* s = a < 0 ? NULL : fmt_bxml_attr_str(d, a, "name"); return s ? s : ""; }
static void join(char out[SND_PATH], const char* asset, const char* ev) { *out = 0; if (*asset && *ev && snprintf(out, SND_PATH, "%s/%s", asset, ev) >= SND_PATH) die("path %s/%s", asset, ev); lower(out); }
static float child_number(const fmt_bxml* d, int n, const char* tag, const char* tag2) { int c = fmt_bxml_find_child(d, n, tag); if (c < 0 && tag2) c = fmt_bxml_find_child(d, n, tag2); fmt_bxml_value v; if (c < 0 || fmt_bxml_node_value(d, c, &v) || !v.count) return 0; return v.kind == FMT_BX_FLOAT ? fmt_bx_f32(&v, 0, 0) : fmt_bx_i32(&v, 0); }
static snd_trig trig(const fmt_bxml* d, int n, int max) { snd_trig t = {0}; if (n < 0) return t; t.on = child_number(d, n, "Enabled", 0) != 0; t.neg = child_number(d, n, "Inverse", 0) != 0; t.value = child_number(d, n, "Float", "Bool"); const float m = max >= 0 ? number(d, max, t.value) : t.value; t.width = fmaxf(m, t.value) - t.value; return t; }
static snd_trig range(float a, float w) { return (snd_trig){1, 0, a, w}; }
static void surfaces(const fmt_bxml* d, int l, const char* asset, snd_surface* to) {
    for (int i = 0; l >= 0 && i < fmt_bxml_child_count(d, l); i++) { const int z = fmt_bxml_child(d, l, i), id = (int)number(d, prop(d, z, "ZoneID"), -1); if (id < 0 || id > 7) continue; snd_surface* s = &to[id]; char k[64];
        join(s->drive, asset, str(d, prop(d, z, "DriveOnEventName"))); join(s->skid, asset, str(d, prop(d, z, "SkidEventName"))); join(s->landing, asset, str(d, prop(d, z, "LandingEventName")));
        for (int j = 0; j < 3; j++) { snprintf(k, 64, "Foley%dEventName", j + 1); join(s->foley[j], asset, str(d, prop(d, z, k))); snprintf(k, 64, "FoleyTire%dEventName", j + 1); join(s->tire_event[j], asset, str(d, prop(d, z, k))); snprintf(k, 64, "FoleyTire%dEventTriggers", j + 1);
            const int t = prop(d, z, k); s->use_skid[j] = number(d, prop(d, t, "UseSkidTrigger"), 0) != 0; s->use_land[j] = number(d, prop(d, t, "UseLandTrigger"), 0) != 0; const int q = prop(d, prop(d, t, "FoleyTireEventTriggers"), "Item00"); if (q < 0) continue; snd_tire* y = &s->tire[j];
            y->side = trig(d, prop(d, q, "SideSlip"), prop(d, q, "SideSlipMax")); y->roll = trig(d, prop(d, q, "RollSlip"), prop(d, q, "RollSlipMax")); y->susp = trig(d, prop(d, q, "SuspensionForce"), prop(d, q, "SuspensionForceMax")); y->ang = trig(d, prop(d, q, "AngularVelocity"), prop(d, q, "AngularVelocityMax"));
            y->in_air = trig(d, prop(d, q, "InAir"), -1); y->landed = trig(d, prop(d, q, "JustLanded"), -1); y->in_water = trig(d, prop(d, q, "TireInWater"), -1); y->hit_water = trig(d, prop(d, q, "TireHitWater"), -1); y->depth = trig(d, prop(d, q, "WaterDepth"), prop(d, q, "WaterDepthMax"));
            y->on = number(d, prop(d, q, "Enabled"), 0) && (y->side.on || y->roll.on || y->susp.on || y->ang.on || y->in_air.on || y->landed.on || y->in_water.on || y->hit_water.on || y->depth.on); } } }
static const char* const SIZES[] = {"MX50cc", "MX125cc", "MX250cc", "MX250f", "MX450f", "ATV450f", "UTV660cc", "Pro2V8", "ProLiteLS7", "SuperBuggy16V"};
static const char* const STATES[] = {"Off", "Drive", "Rev", "Idle", "StartLine", "AccelLight", "AccelPwr", "AccelHalf", "Choke", "DecelHigh", "DecelLow", "Downshift", "Flooding", "SustainHalf", "PanicStart", "PanicLoop", "Shift", "SustainPower", "SustainHigh", "SustainMed", "SustainLow", "Wreck", "EnterAir", "Landing", "ReverseStart", "ReverseLoop"};
static void level(const char* name) {
    fmt_level* lv = fmt_level_open(g_in, name); if (!lv) die("no level %s", name); fmt_scene* sc = fmt_level_scene(lv); static snd_level O; memset(&O, 0, sizeof O); O.magic = SND_LEVEL; static snd_emitter em[64]; static float pt[1024][3];
    for (int i = 0; i < SND_SIZES; i++) O.size[i] = (snd_size){range(0, 1500), range(0, 1500), range(200, 500)};
    int zones = 0, names = 0;
    for (int q = 0; q < fmt_scene_subscene_count(sc); q++) { const char* sub = fmt_scene_subscene_name(sc, q); const size_t z = strlen(sub); if (z < 4 || strcmp(sub + z - 4, "Base")) continue; int n; const fmt_entity* e = fmt_scene_entities(sc, q, &n);
        for (int i = 0; i < n; i++) { const fmt_bxml* d = e[i].doc; const int r = fmt_bxml_find_child(d, e[i].node, "RSData"); const char* t = e[i].type;
            if (!strcmp(t, "AudioTerrainZoneManagerRSData") && !zones++) { const char* a = asset_of(d, prop(d, r, "SoundAsset")); join(O.water, a, str(d, prop(d, r, "WaterEventName"))); surfaces(d, prop(d, r, "ZoneList"), a, O.surface); surfaces(d, prop(d, r, "MaterialList"), a, O.surface + 8);
                const int g = prop(d, r, "VehicleEventTriggers"); for (int s = 0; s < SND_SIZES; s++) { char k[64]; snprintf(k, 64, "MXVehicleEngineSize_%s", SIZES[s]); const int v = prop(d, g, k); if (v < 0) continue; fmt_bxml_value x; const int sk = prop(d, v, "SkidEventTriggers");
                    #define RANGE(node, to) { const int nn = node; if (value(d, nn, &x) && x.kind == FMT_BX_VEC2) to = range(fmt_bx_f32(&x, 0, 0), fmt_bx_f32(&x, 0, 1) - fmt_bx_f32(&x, 0, 0)); else if (nn >= 0) printf("%s %s: range of kind %d\n", name, k, x.kind); }
                    RANGE(prop(d, sk, "TireRollSlipRange"), O.size[s].roll) RANGE(prop(d, sk, "TireSideSlipRange"), O.size[s].side) RANGE(prop(d, prop(d, v, "LandingEventTriggers"), "SuspensionForceRange"), O.size[s].susp) } }
            else if (!strcmp(t, "AudioCollisionManagerRSData") && !names++) { const char* a = asset_of(d, prop(d, r, "SoundAsset")); const int l = prop(d, r, "MaterialList"); for (int k = 0; l >= 0 && k < fmt_bxml_child_count(d, l); k++) { const int m = fmt_bxml_child(d, l, k), id = (int)number(d, prop(d, m, "MaterialID"), -1); if (id >= SND_COLLISIONS) die("material %d", id); if (id >= 0) join(O.collision[id], a, str(d, prop(d, m, "EventName"))); } }
            else if (!strcmp(t, "AudioCrowdEmitterRSData") || !strcmp(t, "AudioEmitterRSData") || !strcmp(t, "AudioLineEmitterRSData")) { if (O.emitters == 64) die("emitters"); snd_emitter* o = &em[O.emitters]; memset(o, 0, sizeof *o); const int ae = prop(d, r, "AudioEmitter"); o->kind = t[5] == 'C' ? 0 : t[5] == 'E' ? 1 : 2;
                if (o->kind) { join(o->path, asset_of(d, prop(d, ae, "SoundAsset")), str(d, prop(d, ae, "DesignerEventName"))); if (!*o->path) continue; }
                const int near = prop(d, ae, "MinDistance") >= 0; o->min = number(d, prop(d, ae, near ? "MinDistance" : "InnerRadius"), 1); o->max = number(d, prop(d, ae, near ? "MaxDistance" : "OuterRadius"), 10000); o->start = number(d, prop(d, ae, prop(d, ae, "AutoStart") >= 0 ? "AutoStart" : "StartEnabled"), 0) != 0; o->point = O.points;
                float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}; fmt_entity_matrix(&e[i], m); for (int k = 0; k < 3; k++) { const float len = sqrtf(m[4 * k] * m[4 * k] + m[4 * k + 1] * m[4 * k + 1] + m[4 * k + 2] * m[4 * k + 2]); for (int j = 0; j < 3 && len > 0; j++) m[4 * k + j] /= len; }
                const int pl = o->kind == 1 ? -1 : prop(d, r, "PointList"), lv3 = pl >= 0 && fmt_bxml_child_count(d, pl) ? fmt_bxml_child(d, pl, 0) : -1;
                for (int k = 0; lv3 >= 0 && k < fmt_bxml_child_count(d, lv3); k++) { fmt_bxml_value v; if (fmt_bxml_node_value(d, fmt_bxml_child(d, lv3, k), &v) || v.kind != FMT_BX_VEC3) continue; float p[3]; fmt_bx_floats(&v, 0, p); if (O.points == 1024) die("points"); for (int j = 0; j < 3; j++) pt[O.points][j] = m[12 + j] + m[j] * p[0] + m[4 + j] * p[1] + m[8 + j] * p[2]; O.points++; }
                if (O.points == o->point) memcpy(pt[O.points++], m + 12, 12); o->npoints = O.points - o->point; O.emitters++; } } }
    if (!zones || !names) printf("%s: zones %d, collisions %d\n", name, zones, names);
    const fmt_database* db = fmt_install_db(g_in, name); char seen[20][64]; int ns = 0; for (int p = 0; p < db->npackages; p++) for (int a = 0; a < db->packages[p].nassets; a++) { const fmt_asset* s = &db->packages[p].assets[a]; if (strcmp(s->type, "sound") || !strcmp(s->name, "Default")) continue; int k = 0; while (k < ns && strcmp(seen[k], s->name)) k++; if (k < ns) continue; if (ns == 20) die("projects"); snprintf(seen[ns++], 64, "%s", s->name); if (project(name, &db->packages[p], s->name, O.project[O.projects])) O.projects++; }
    char path[512]; snprintf(path, sizeof path, "%s/%s.lvl", g_out, name); FILE* f = fopen(path, "wb"); fwrite(&O, sizeof O, 1, f); fwrite(em, sizeof *em, O.emitters, f); fwrite(pt, 12, O.points, f); fclose(f); printf("%s: %d projects, %d emitters, %d points\n", name, O.projects, O.emitters, O.points);
}
/* ---- what every race and the menus share ---- */
static fmt_bxml* table(const char* db, const char* pk, const char* name) { fmt_buf b = {0}; const fmt_package* p = fmt_db_package(fmt_install_db(g_in, db), pk); if (!p || fmt_install_read(g_in, fmt_package_find(p, name, "bxml"), &b)) die("no %s", name); return fmt_bxml_parse(b.data, b.size); }
static const char* attr(const fmt_bxml* d, int n, const char* k) { const char* s = fmt_bxml_attr_str(d, n, k); return s ? s : ""; }
static float seconds(const fmt_bxml* d, int n) { fmt_bxml_value v; return fmt_bxml_node_value(d, n, &v) || v.kind != FMT_BX_STRING ? 0 : atof(v.str); }
static snd_common C;
static void music_map(void) {
    const fmt_bxml* d = table("Music", "MusicConfig", "MusicAudioMap"); const int j = fmt_bxml_find_child(d, 0, "Jukebox"), s = fmt_bxml_find_child(d, 0, "ScenarioMusic"), u = fmt_bxml_find_child(d, 0, "UI");
    for (int i = 0; i < fmt_bxml_child_count(d, j); i++) { const int n = fmt_bxml_child(d, j, i); if (!strcmp(fmt_bxml_tag(d, n), "Track")) { snd_track* t = &C.song[C.songs++]; snprintf(t->bank, 32, "%s", attr(d, n, "BankName")); snprintf(t->title, 96, "%s - %s", attr(d, n, "ArtistName"), attr(d, n, "SongName")); t->volume = 1; }
        else if (!strcmp(fmt_bxml_tag(d, n), "ActivityTransitionTimes")) for (int k = 0; k < fmt_bxml_child_count(d, n) && k < 32; k++) C.song_in[k] = seconds(d, fmt_bxml_child(d, n, k)); }
    for (int i = 0; i < fmt_bxml_child_count(d, s); i++) { const int n = fmt_bxml_child(d, s, i); if (!strcmp(fmt_bxml_tag(d, n), "Score")) { snd_track* t = &C.score[C.scores++]; snprintf(t->bank, 32, "%s", attr(d, n, "BankName")); snprintf(t->title, 96, "%s", attr(d, n, "Name")); t->volume = 1; }
        else if (!strcmp(fmt_bxml_tag(d, n), "ActivityTransitionTimes")) for (int k = 0; k < fmt_bxml_child_count(d, n) && k < 32; k++) { fmt_bxml_value v; if (!fmt_bxml_node_value(d, fmt_bxml_child(d, n, k), &v) && v.kind == FMT_BX_STRING) { char* e; C.score_in[k] = strtof(v.str, &e); e = strchr(e, ','); C.score_out[k] = e ? atof(e + 1) : 1; } } }
    for (int i = 0; i < fmt_bxml_child_count(d, u); i++) { const int n = fmt_bxml_child(d, u, i); if (strcmp(fmt_bxml_tag(d, n), "Theme")) continue; snd_track* t = &C.theme[C.themes++]; snprintf(t->bank, 32, "%s", attr(d, n, "SoundBankAsset")); snprintf(t->title, 96, "%s", attr(d, n, "Package")); t->volume = 0.501f; } /* the volume of UI_MUS/PLAY_01..03 */
}
static void song(const char* bank) {
    const fmt_asset* a = fmt_db_find(fmt_install_db(g_in, "Music"), bank, "soundbnk"); fmt_buf b = {0}; fsb k; if (!a || fmt_install_read(g_in, a, &b) || !fsb_parse(b.data, b.size, &k)) { printf("no song %s\n", bank); return; }
    const fsb_sample* m = &k.samples[0]; take one = {.raw = k.data + m->offset, .n = m->bytes, .frames = m->samples, .ch = m->channels, .rate = m->rate, .to = 44100, .loop = !strncmp(bank, "UI_MUS", 6)}; decode(&one, 1); const int got = one.got; int16_t* pcm = one.pcm; if (!pcm) { printf("no song in %s\n", bank); return; } snd_song h = {SND_SONG, 44100, m->channels, got}; uint8_t* o = malloc(got + 16); g_sig = g_err = 0; const size_t n = encode(pcm, got, m->channels, h.first, h.index, o);
    char path[512]; snprintf(path, sizeof path, "%s/music/%s.adp", g_out, bank); FILE* f = fopen(path, "wb"); fwrite(&h, sizeof h, 1, f); fwrite(o, 1, n, f); fclose(f); printf("%s: %d s, %d Hz %d, %zu KB, noise %.1f dB\n", bank, got / 44100, m->rate, m->channels, n >> 10, 10 * log10(g_sig / (g_err + 1e-9))); free(o); free(pcm); free(k.samples); fmt_buf_free(&b);
}
static void common(void) {
    C.magic = SND_COMMON; music_map(); char junk[64];
    { const fmt_bxml* d = table("VehicleEngineAudio", "EngineState", "AudioEngineStates"); for (int i = 0; i < (int)fmt_bxml_node_count(d); i++) { const char* t = fmt_bxml_tag(d, i); if (strncmp(t, "MXVehicleEngineSize_", 20)) continue; int z = 0; while (z < SND_SIZES && strcmp(t + 20, SIZES[z])) z++; const char* sound = attr(d, i, "sound"); if (!*sound) { const int c = fmt_bxml_find_child(d, i, "sound"); fmt_bxml_value v; if (c >= 0 && !fmt_bxml_node_value(d, c, &v) && v.kind == FMT_BX_STRING) sound = v.str; } if (z == SND_SIZES || !*sound) { printf("engine %s not used\n", t); continue; }
        const fmt_package* p = fmt_db_package(fmt_install_db(g_in, "VehicleEngineAudio"), t); if (!p || !project("VehicleEngineAudio", p, sound, C.engine_file[z])) { snprintf(C.engine_file[z], 64, "=%s", sound); }
        for (int c = 0; c < fmt_bxml_child_count(d, i); c++) { const int n = fmt_bxml_child(d, i, c); fmt_bxml_value v; const char* no = attr(d, n, "notused"); if (*no == 'T' || *no == 't') continue; if (fmt_bxml_node_value(d, n, &v) || v.kind != FMT_BX_STRING) continue; for (int s = 0; s < SND_STATES; s++) if (!strcmp(fmt_bxml_tag(d, n), STATES[s])) join(C.state[z][s], sound, v.str); } } }
    for (int z = 0; z < SND_SIZES; z++) if (C.engine_file[z][0] == '=') { const size_t n = strlen(C.engine_file[z]) - 1; int k = 0; while (k < SND_SIZES && (strncmp(C.engine_file[k], C.engine_file[z] + 1, n) || C.engine_file[k][n] != '-')) k++; if (k < SND_SIZES) strcpy(C.engine_file[z], C.engine_file[k]); else { printf("no engine %s\n", SIZES[z]); C.engine_file[z][0] = 0; } } /* the 50 cc names the 125's project */
    { const fmt_bxml* d = table("CrowdSoundProjects", "Crowd_Config", "CrowdAudioParameters"); for (int i = 0; i < (int)fmt_bxml_node_count(d); i++) if (!strcmp(fmt_bxml_tag(d, i), "Assets")) join(C.crowd[!strcmp(attr(d, i, "Type"), "CROWDTYPE_OUTDOOR")], attr(d, i, "SoundAsset"), attr(d, i, "EventCategory")); }
    /* the projects by themselves */
    static const char* const more[][3] = {{"VehicleFoleyAudio", "GeneralFoley", "VEHICLE_FOLEY_01"}, {"VehicleFoleyAudio", "GeneralFoley", "RIDER_AUDIO"}, {"CrowdSoundProjects", "Crowd_Large_Stadium", "CROWD_IND_LRG"}, {"CrowdSoundProjects", "Crowd_Large_Outdoor", "CROWD_OUT_LRG"}, {"UIAudio", "SFX", "UI_02"}};
    static const char* const acts[] = {"NATIONALS", "SUPERCROSS", "WAYPOINT", "FREERIDE", "TERRACROSS", "POWERCROSS", "FREESTYLE"}; static const char* const voice[][2] = {{"NATIONAL", "NATIONAL"}, {"SUPERCROSS", "SUPERCROSS"}, {"WAYPOINT", "WAYPOINTRACE"}, {"FREERIDE", "FREERIDE"}, {"OMNICROSS", "TERRACROSS"}, {"CHAMPION_SPORT", "POWERCROSS"}, {"FREESTYLE", "FREESTYLE"}};
    #define KEEP(db, pk, as) { const fmt_package* p = fmt_db_package(fmt_install_db(g_in, db), pk); char from[600], to[600]; if (!p || !project(db, p, as, junk)) printf("no %s\n", as); else { snprintf(from, 600, "%s/%s", g_out, junk); snprintf(to, 600, "%s/%s.snd", g_out, as); rename(from, to); } }
    for (int i = 0; i < 5; i++) KEEP(more[i][0], more[i][1], more[i][2]) for (int i = 0; i < 7; i++) { char pk[64], as[64]; snprintf(pk, 64, "Audio_ACTIVITY_%s", acts[i]); snprintf(as, 64, "ACTIVITY_%s", acts[i]); KEEP("AudioLocalizedActivity", pk, as) snprintf(pk, 64, "Audio_Loc_%s.ENG", voice[i][0]); snprintf(as, 64, "%s_ENG", voice[i][1]); KEEP("AudioLocalizedActivity", pk, as) }
    KEEP("AudioLocalizedActivity", "Audio_Loc_TAG.ENG", "TAG_ENG") KEEP("AudioLocalizedActivity", "Audio_Loc_SNAKE.ENG", "SNAKE_ENG") KEEP("AudioLocalizedActivity", "Audio_Loc_OUTBREAK.ENG", "OUTBREAK_ENG") /* the mini games' announcers */
    { FILE* f = fopen(DATA_DIR "/game/UIRegistry.xml", "r"); static char text[1 << 18]; text[fread(text, 1, sizeof text - 1, f)] = 0; fclose(f); for (const char* p = text; C.uis < 64 && (p = strstr(p, "<UISound eventName=\"")); p += 8) { char ev[SND_PATH], n[32]; if (sscanf(p, "<UISound eventName=\"%79[^\"]\" UIName=\"%31[^\"]\"", ev, n) != 2) continue; lower(ev); strcpy(C.ui[C.uis].name, n); strcpy(C.ui[C.uis++].path, ev); } }
    char path[512]; snprintf(path, sizeof path, "%s/common.dat", g_out); FILE* f = fopen(path, "wb"); fwrite(&C, sizeof C, 1, f); fclose(f); printf("common: %d themes, %d songs, %d scores, %d menu sounds; crowds %s, %s\n", C.themes, C.songs, C.scores, C.uis, C.crowd[0], C.crowd[1]);
}
int main(int c, char** v) {
    if (c < 3) return 1; g_out = v[1]; g_in = fmt_install_open(DATA_DIR "/game"); setvbuf(stdout, NULL, _IOLBF, 0);
    if (!strcmp(v[2], "common")) common(); else if (!strcmp(v[2], "level")) for (int i = 3; i < c; i++) level(v[i]);
    else if (!strcmp(v[2], "songs")) { music_map(); for (int i = 0; i < C.themes; i++) puts(C.theme[i].bank); for (int i = 0; i < C.songs; i++) puts(C.song[i].bank); for (int i = 0; i < C.scores; i++) puts(C.score[i].bank); }
    else if (!strcmp(v[2], "song")) for (int i = 3; i < c; i++) song(v[i]);
    return 0;
}
