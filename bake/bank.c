#include "bank.h"

#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdio.h>

typedef struct { const uint8_t* d; size_t p, n; int bad; } reader;
static const uint8_t* raw(reader* r, size_t n) {
    if (r->bad || n > r->n - r->p) { r->bad = 1; return NULL; }
    const uint8_t* at = r->d + r->p;
    r->p += n;
    return at;
}
static uint32_t u32(reader* r) { uint32_t v = 0; const uint8_t* p = raw(r, 4); if (p) memcpy(&v, p, 4); return v; }
static uint16_t u16(reader* r) { uint16_t v = 0; const uint8_t* p = raw(r, 2); if (p) memcpy(&v, p, 2); return v; }
static float f32(reader* r) { float v = 0; const uint8_t* p = raw(r, 4); if (p) memcpy(&v, p, 4); return v; }
static void str(reader* r, char* out, size_t max) {
    const uint32_t n = u32(r);
    const uint8_t* p = raw(r, n);
    size_t k = 0;
    if (p)
        for (; k < n && k + 1 < max && p[k]; k++) out[k] = (char)p[k];
    if (max) out[k] = 0;
}
static int count(reader* r) {
    const uint32_t n = u32(r);
    if (n > 100000) r->bad = 1;
    return r->bad ? 0 : (int)n;
}
static void prop(reader* r) {
    str(r, NULL, 0);
    const uint32_t t = u32(r);
    if (t <= 1) raw(r, 4);
    else if (t == 2) str(r, NULL, 0);
}
static void category(reader* r, int depth) {
    str(r, NULL, 0);
    raw(r, 16);
    const int n = count(r);
    for (int i = 0; i < n && !r->bad && depth < 8; i++) category(r, depth + 1);
}

static void instance(reader* r, fev_instance* s) {
    s->def = u16(r);
    s->start = f32(r);
    s->length = f32(r);
    s->autopitch = u32(r);
    s->oneshot = (int)u32(r); /* 0 loop, 1 one shot, 2 loop and cancel */
    s->loop = s->oneshot != 1;
    s->autopitch_parameter = (int)u32(r);
    raw(r, 16);
    s->volume = f32(r);
    s->fade_in = f32(r);
    s->fade_out = f32(r);
    raw(r, 8);
}

static void event(reader* r, fev* f, const char* path, int* cap) {
    if (f->nevents == *cap) {
        *cap = *cap ? *cap * 2 : 64;
        f->events = realloc(f->events, (size_t)*cap * sizeof *f->events);
    }
    fev_event* e = &f->events[f->nevents++];
    memset(e, 0, sizeof *e);
    const uint32_t type = u32(r);
    char name[64];
    str(r, name, sizeof name);
    snprintf(e->path, sizeof e->path, "%s/%s", path, name);
    raw(r, 4 + 2 + 2 + 8); /* guid */
    e->volume = f32(r);
    e->pitch = f32(r);
    e->pitch_random = f32(r);
    e->volume_random = f32(r);
    u32(r);
    e->max_playbacks = u32(r);
    u32(r);
    e->mode = u32(r);
    e->min = f32(r);
    e->max = f32(r);
    raw(r, 4);
    raw(r, 8 * 4); /* speaker levels */
    raw(r, 3 * 4);
    e->behaviour = u32(r);
    raw(r, 4);
    raw(r, 3 * 4);
    e->fade_in_ms = u32(r);
    e->fade_out_ms = u32(r);
    raw(r, 16);
    if (type == 0x10) { /* a simple event: one instance */
        u32(r);
        e->nlayers = 1;
        e->layers = calloc(1, sizeof *e->layers);
        e->layers->ninstances = 1;
        e->layers->instances = calloc(1, sizeof *e->layers->instances);
        instance(r, e->layers->instances);
        for (int n = count(r), i = 0; i < n && !r->bad; i++) str(r, NULL, 0);
        return;
    }
    e->nlayers = count(r);
    e->layers = calloc((size_t)e->nlayers + 1, sizeof *e->layers);
    for (int i = 0; i < e->nlayers && !r->bad; i++) {
        fev_layer* l = &e->layers[i];
        u16(r);
        u16(r);
        l->control = u16(r);
        l->ninstances = u16(r);
        l->nenvelopes = u16(r);
        l->instances = calloc((size_t)l->ninstances + 1, sizeof *l->instances);
        l->envelopes = calloc((size_t)l->nenvelopes + 1, sizeof *l->envelopes);
        for (int k = 0; k < l->ninstances && !r->bad; k++) instance(r, &l->instances[k]);
        for (int k = 0; k < l->nenvelopes && !r->bad; k++) {
            fev_envelope* v = &l->envelopes[k];
            v->dsp_owner = (int)u32(r);
            str(r, v->dsp, sizeof v->dsp);
            v->dsp_param = u32(r);
            v->flags = u32(r);
            u32(r);
            v->npoints = count(r);
            v->points = calloc((size_t)v->npoints + 1, sizeof *v->points);
            for (int q = 0; q < v->npoints && !r->bad; q++) {
                v->points[q].x = f32(r);
                v->points[q].y = f32(r);
                v->points[q].shape = u32(r);
            }
            v->control = u32(r);
            v->log = u32(r);
        }
    }
    e->nparameters = count(r);
    e->parameters = calloc((size_t)e->nparameters + 1, sizeof *e->parameters);
    for (int i = 0; i < e->nparameters && !r->bad; i++) {
        fev_parameter* p = &e->parameters[i];
        str(r, p->name, sizeof p->name);
        p->initial = f32(r);
        p->min = f32(r);
        p->max = f32(r);
        p->flags = u32(r);
        raw(r, 8);
        const int n = count(r);
        raw(r, 4 * (size_t)n);
    }
    for (int n = count(r), i = 0; i < n && !r->bad; i++) prop(r);
    for (int n = count(r), i = 0; i < n && !r->bad; i++) str(r, NULL, 0);
}

static void group(reader* r, fev* f, const char* parent, int* cap, int depth) {
    char name[64], path[96];
    str(r, name, sizeof name);
    snprintf(path, sizeof path, "%s%s%s", parent, *parent ? "/" : "", name);
    for (int n = count(r), i = 0; i < n && !r->bad; i++) prop(r);
    const int groups = count(r), events = count(r);
    for (int i = 0; i < groups && !r->bad && depth < 8; i++) group(r, f, path, cap, depth + 1);
    for (int i = 0; i < events && !r->bad; i++) event(r, f, path, cap);
}

fev* fev_parse(const uint8_t* asset, size_t n) {
    size_t at = 0;
    while (at + 4 <= n && at < 0x2000 && memcmp(asset + at, "FEV1", 4)) at++;
    if (at + 4 > n || memcmp(asset + at, "FEV1", 4)) return NULL;
    reader r = {asset, at + 4, n, 0};
    if (u32(&r) != 0x003a0000) return NULL;
    raw(&r, 8);
    fev* f = calloc(1, sizeof *f);
    str(&r, f->name, sizeof f->name);
    for (int k = count(&r), i = 0; i < k && !r.bad; i++) {
        raw(&r, 8);
        str(&r, NULL, 0);
    }
    category(&r, 0);
    int cap = 0;
    for (int k = count(&r), i = 0; i < k && !r.bad; i++) group(&r, f, "", &cap, 0);
    /* the sound definitions' property blocks, then the definitions that use them */
    const int nblocks = count(&r);
    fev_sounddef* blocks = calloc((size_t)nblocks + 1, sizeof *blocks);
    for (int i = 0; i < nblocks && !r.bad; i++) {
        fev_sounddef* b = &blocks[i];
        b->play_mode = u32(&r);
        b->spawn_min = u32(&r);
        b->spawn_max = u32(&r);
        b->most = u32(&r);
        b->volume = f32(&r);
        raw(&r, 4 + 8);
        b->volume_random = f32(&r); /* the least volume of the random range */
        b->pitch = f32(&r);
        raw(&r, 4 + 8);
        b->pitch_random = f32(&r);
        raw(&r, 4);
    }
    f->ndefs = count(&r);
    f->defs = calloc((size_t)f->ndefs + 1, sizeof *f->defs);
    for (int i = 0; i < f->ndefs && !r.bad; i++) {
        fev_sounddef* d = &f->defs[i];
        char name[64];
        str(&r, name, sizeof name);
        const uint32_t block = u32(&r);
        if (block < (uint32_t)nblocks) *d = blocks[block];
        memcpy(d->name, name, sizeof name);
        const int entries = count(&r);
        d->waves = calloc((size_t)entries + 1, sizeof *d->waves);
        d->nwaves = 0;
        for (int k = 0; k < entries && !r.bad; k++) {
            const uint32_t type = u32(&r);
            const int weight = (int)u32(&r);
            fev_wave* w = &d->waves[d->nwaves++];
            w->weight = weight;
            w->index = -1;
            if (type == 0) {
                str(&r, w->wave, sizeof w->wave);
                str(&r, w->bank, sizeof w->bank);
                w->index = (int)u32(&r);
                u32(&r);
            } else if (type == 1) raw(&r, 8);
        }
    }
    free(blocks);
    if (r.bad) { free(f->events); free(f->defs); free(f); return NULL; } /* the small arrays stay: a broken file is not retried */
    return f;
}

const fev_event* fev_find(const fev* f, const char* path) {
    for (int i = 0; f && i < f->nevents; i++)
        if (!strcasecmp(f->events[i].path, path)) return &f->events[i];
    return NULL;
}

int fsb_parse(const uint8_t* asset, size_t n, fsb* out) {
    size_t at = 0;
    while (at + 4 <= n && at < 0x100 && memcmp(asset + at, "FSB", 3)) at++;
    if (at + 0x30 > n || memcmp(asset + at, "FSB", 3) || (asset[at + 3] != '3' && asset[at + 3] != '4')) return 0;
    const uint8_t* b = asset + at;
    n -= at;
    const size_t base = b[3] == '4' ? 0x30 : 0x18;
    uint32_t count_, headers, mode;
    memcpy(&count_, b + 4, 4);
    memcpy(&headers, b + 8, 4);
    memcpy(&mode, b + 20, 4);
    if ((mode & 2) || count_ > 100000 || base + headers > n) return 0;
    out->n = (int)count_;
    out->samples = calloc(count_ + 1, sizeof *out->samples);
    out->data = b;
    size_t p = base, offset = base + headers;
    for (uint32_t i = 0; i < count_; i++) {
        if (p + 64 > n) { free(out->samples); return 0; }
        fsb_sample* s = &out->samples[i];
        uint16_t size, channels;
        uint32_t v[6];
        memcpy(&size, b + p, 2);
        memcpy(s->name, b + p + 2, 30);
        memcpy(v, b + p + 32, sizeof v);
        memcpy(&channels, b + p + 62, 2);
        s->samples = (int)v[0];
        s->bytes = v[1];
        s->loop_start = (int)v[2];
        s->loop_end = (int)v[3];
        s->mode = v[4];
        s->rate = (int)v[5];
        s->channels = channels ? channels : (s->mode & 0x40) ? 2 : 1;
        s->offset = offset;
        if (offset + s->bytes > n || size < 64) { free(out->samples); return 0; }
        offset += s->bytes;
        p += size;
    }
    return 1;
}

size_t mpeg_frame(const uint8_t* p, size_t n, int* rate, int* channels) {
    static const int v1[4][15] = {{0},
                                  {0, 32, 64, 96, 128, 160, 192, 224, 256, 288, 320, 352, 384, 416, 448},
                                  {0, 32, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384},
                                  {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320}};
    static const int v2[4][15] = {{0},
                                  {0, 32, 48, 56, 64, 80, 96, 112, 128, 144, 160, 176, 192, 224, 256},
                                  {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160},
                                  {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160}};
    static const int rates[4][3] = {{0}, {44100, 48000, 32000}, {22050, 24000, 16000}, {11025, 12000, 8000}};
    if (n < 4 || p[0] != 0xff || (p[1] & 0xe0) != 0xe0) return 0;
    const int vbits = p[1] >> 3 & 3, lbits = p[1] >> 1 & 3;
    if (vbits == 1 || !lbits) return 0;
    const int version = vbits == 3 ? 1 : vbits == 2 ? 2 : 3, layer = 4 - lbits;
    const int bi = p[2] >> 4, si = p[2] >> 2 & 3, pad = p[2] >> 1 & 1;
    if (!bi || bi == 15 || si == 3) return 0;
    const int br = (version == 1 ? v1 : v2)[layer][bi] * 1000;
    *rate = rates[version][si];
    *channels = p[3] >> 6 == 3 ? 1 : 2;
    if (layer == 1) return (size_t)(12 * br / *rate + pad) * 4;
    return (size_t)((layer == 2 || version == 1 ? 1152 : 576) / 8 * br / *rate + pad);
}

size_t mpeg_clean(const uint8_t* in, size_t n, uint8_t* out, int* rate, int* channels) {
    size_t p = 0, o = 0;
    while (p < n) {
        int r, c;
        const size_t len = mpeg_frame(in + p, n - p, &r, &c);
        if (!len) { p++; continue; }
        *rate = r;
        *channels = c;
        if (p + len > n) break;
        memcpy(out + o, in + p, len);
        o += len;
        p += len;
    }
    return o;
}
