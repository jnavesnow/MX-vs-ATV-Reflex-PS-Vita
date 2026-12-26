#include <unistd.h>
#include "ui.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/stat.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "fmt_bxml.h"
#include "fmt_db.h"
#include "store.h"
#include "../app/shared.h"
#include "events.h"
#include "sfx.h"
#include "models.h"
typedef unsigned GLuint;
static unsigned picture_add(const store_entry* e, const uint8_t* bytes);
#include <ctype.h>
#include <psp2/kernel/processmgr.h>


/* ---- the install ---- */
static fmt_install* g_in;
static const char* g_extra_package;
/* the order the original front end searches its packages in */
static const char* const PACKAGES[] = {"FrontEnd.ENG", "Shared.ENG", "BaseLocalized.ENG", "Base", "InGame.ENG", "FrontEndIntro.ENG"};
#define NPACKAGES ((int)(sizeof PACKAGES / sizeof *PACKAGES))

static const fmt_package* package(const char* name) {
    const fmt_database* d = fmt_install_db(g_in, "MXUI");
    return d ? fmt_db_package(d, name) : NULL;
}
static const fmt_asset* find(const char* name, const char* type) {
    for (int i = 0; i < NPACKAGES; i++) {
        const fmt_package* p = package(PACKAGES[i]);
        const fmt_asset* a = p ? fmt_package_find(p, name, type) : NULL;
        if (a) return a;
    }
    const fmt_package* extra = g_extra_package ? package(g_extra_package) : NULL; /* the HUD's */
    return extra ? fmt_package_find(extra, name, type) : NULL;
}
static int read_asset(const fmt_asset* a, fmt_buf* out) { return a && fmt_install_read(g_in, a, out) == 0; }

static uint32_t u32(const uint8_t* p) { uint32_t v; memcpy(&v, p, 4); return v; }
static uint16_t u16(const uint8_t* p) { uint16_t v; memcpy(&v, p, 2); return v; }
static int16_t i16(const uint8_t* p) { int16_t v; memcpy(&v, p, 2); return v; }
static float f32(const uint8_t* p) { float v; memcpy(&v, p, 4); return v; }

/* ---- textures and materials ---- */
typedef struct { GLuint tex; float u0, v0, u1, v1; int w, h; } material;
static struct { const fmt_asset* a; GLuint tex; int w, h; } g_tex[256];
static int g_ntex;

static material texture(const fmt_asset* a) {
    material m = {0, 0, 0, 1, 1, 0, 0};
    for (int i = 0; i < g_ntex; i++)
        if (g_tex[i].a == a) { m.tex = g_tex[i].tex; m.w = g_tex[i].w; m.h = g_tex[i].h; return m; }
    fmt_buf b = {0};
    if (!read_asset(a, &b)) { fmt_buf_free(&b); return m; }
    const store_entry* e = store_entry_of(a); m.tex = picture_add(e, b.data); m.w = e->w; m.h = e->h;
    if (g_ntex < 256) { g_tex[g_ntex].a = a; g_tex[g_ntex].tex = m.tex; g_tex[g_ntex].w = m.w; g_tex[g_ntex].h = m.h; g_ntex++; }
    fmt_buf_free(&b);
    return m;
}

/* a sprite of a package's texture atlas: u32 4, u32 textures, u32 total, names[64]; per texture u16 w h, u32 count, records
 * of name[64], f32 u0 u1 v0 v1, u16 w h (84 bytes, 88 in a few files) */
static int sprite(const fmt_package* p, const char* name, material* out) {
    for (int k = 0; k < p->nassets; k++) {
        if (strcmp(p->assets[k].type, "texatlas")) continue;
        fmt_buf b = {0};
        if (!read_asset(&p->assets[k], &b) || b.size < 16 || u32(b.data) != 4) { fmt_buf_free(&b); continue; }
        const int nt = (int)u32(b.data + 4);
        size_t at = 12 + 64 * (size_t)nt;
        for (int t = 0; t < nt && nt <= 8 && at + 8 <= b.size; t++) {
            const uint32_t count = u32(b.data + at + 4);
            at += 8;
            int stride = 0;
            for (int s = 84; s <= 88 && !stride; s += 4) {
                if (at + (size_t)s * count > b.size) continue;
                int ok = 1;
                for (uint32_t i = 0; i < count && ok; i++) {
                    const uint8_t* r = b.data + at + i * s;
                    ok = r[0] && r[1] && r[2] && f32(r + 64) >= 0 && f32(r + 64) < f32(r + 68) && f32(r + 68) <= 1.0001f && f32(r + 72) >= 0 && f32(r + 72) < f32(r + 76) && f32(r + 76) <= 1.0001f;
                }
                if (ok) stride = s;
            }
            if (!stride) break;
            for (uint32_t i = 0; i < count; i++) {
                const uint8_t* r = b.data + at + i * stride;
                if (strncasecmp((const char*)r, name, 64)) continue;
                char tex[65] = {0};
                memcpy(tex, b.data + 12 + 64 * t, 64);
                const fmt_asset* a = fmt_package_find(p, tex, "texture");
                if (!a) continue;
                *out = texture(a);
                out->u0 = f32(r + 64); out->u1 = f32(r + 68); out->v0 = f32(r + 72); out->v1 = f32(r + 76);
                out->w = u16(r + 80); out->h = u16(r + 82);
                fmt_buf_free(&b);
                return 1;
            }
            at += (size_t)stride * count;
        }
        fmt_buf_free(&b);
    }
    return 0;
}

static material material_named(const char* name) {
    material m = {0, 0, 0, 1, 1, 0, 0};
    const fmt_asset* a = find(name, "texture");
    if (a) return texture(a);
    for (int i = 0; i < NPACKAGES; i++) {
        const fmt_package* p = package(PACKAGES[i]);
        if (p && sprite(p, name, &m)) return m;
    }
    say("menu art %s not found", name);
    return m;
}

/* ---- fonts: "cell" metrics + a texture of the same name ---- */
typedef struct { uint32_t code; float u0, v0, u1, v1; int w, left, right, h, bottom; } glyph;
typedef struct { char name[64]; float size, spacing; int n; glyph* g; GLuint tex; const glyph* low[256]; } font;
static font g_fonts[12];
static int g_nfonts;

static font* font_named(const char* name) {
    for (int i = 0; i < g_nfonts; i++)
        if (!strcmp(g_fonts[i].name, name)) return &g_fonts[i];
    fmt_buf b = {0};
    const fmt_asset* cell = find(name, "cell");
    const fmt_asset* tex = find(name, "texture");
    if (g_nfonts == 12 || !tex || !read_asset(cell, &b) || b.size < 16) { fmt_buf_free(&b); say("menu font %s not found", name); return NULL; }
    font* f = &g_fonts[g_nfonts++];
    snprintf(f->name, sizeof f->name, "%s", name);
    f->spacing = u16(b.data + 6);
    f->size = f32(b.data + 8);
    f->n = (int)u32(b.data + 12);
    if (16 + 36 * (size_t)f->n > b.size) f->n = 0;
    f->g = calloc((size_t)f->n + 1, sizeof *f->g);
    for (int i = 0; i < f->n; i++) {
        const uint8_t* p = b.data + 16 + 36 * i;
        glyph g = {u32(p), f32(p + 4), f32(p + 8), f32(p + 12), f32(p + 16), u16(p + 24), i16(p + 26), i16(p + 28), u16(p + 30), i16(p + 32)};
        f->g[i] = g;
    }
    for (int i = f->n - 1; i >= 0; i--) if (f->g[i].code < 256) f->low[f->g[i].code] = &f->g[i];
    for (int i = 0; i < 256; i++) if (!f->low[i]) f->low[i] = f->low['?'];
    f->tex = texture(tex).tex;
    fmt_buf_free(&b);
    return f;
}
static const glyph* glyph_of(const font* f, uint32_t c) {
    if (c < 256) return f->low[c];
    const glyph* q = NULL;
    for (int i = 0; i < f->n; i++) {
        if (f->g[i].code == c) return &f->g[i];
        if (f->g[i].code == '?') q = &f->g[i];
    }
    return q;
}

/* ---- strings ("localiz") ----
 * u32 2, u32 count, u32 key bytes, the keys, u32 length[count] (characters), u32 characters in all, then each text in key order:
 * length characters (NULs included) and a NUL. A '?' placeholder of an EMB_ key is followed by its NUL-terminated template. */
static struct { fmt_buf data; const char** keys; const uint8_t** values; int n; int* hash; } g_strings[8];
static uint32_t key_hash(const char* k) { uint32_t h = 2166136261u; while (*k) h = (h ^ (uint8_t)*k++) * 16777619u; return h; }
static int g_ntables;

static void strings_add(const fmt_asset* a, const char* table);
static void strings_load(const char* package_name, const char* table) {
    const fmt_package* pk = package(package_name);
    strings_add(pk ? fmt_package_find(pk, table, "localiz") : NULL, table);
}
/* the DLC tracks' names are in the DLC's own database */
static void strings_dlc(void) {
    for (int k = 3; k <= 5; k++) {
        char database[32], table[64], suffixed[72];
        snprintf(database, sizeof database, "MXUI_DLC%03d", k);
        snprintf(table, sizeof table, "MXTables_DLC%03d_StoreProducts", k);
        snprintf(suffixed, sizeof suffixed, "%s.ENG", table);
        if (!fmt_install_has_db(g_in, database)) continue;
        const fmt_database* d = fmt_install_db(g_in, database);
        const fmt_asset* a = NULL;
        for (int p = 0; d && !a && p < d->npackages; p++) {
            a = fmt_package_find(&d->packages[p], suffixed, "localiz");
            if (!a) a = fmt_package_find(&d->packages[p], table, "localiz");
        }
        if (a) strings_add(a, table);
    }
}
static void strings_add(const fmt_asset* a, const char* table) {
    fmt_buf* s = &g_strings[g_ntables].data;
    if (g_ntables == 8 || !read_asset(a, s) || s->size < 12 || u32(s->data) != 2) { say("menu strings %s not read", table); return; }
    const uint8_t* d = s->data;
    const int n = (int)u32(d + 4);
    const size_t pool = u32(d + 8), end = s->size;
    if (n <= 0 || n > 30000 || 16 + pool + 4 * (size_t)n > end) return;
    const char** keys = calloc((size_t)n, sizeof *keys);
    const uint8_t** values = calloc((size_t)n, sizeof *values);
    const uint8_t* lengths = d + 12 + pool;
    size_t p = 12;
    for (int i = 0; i < n && p < 12 + pool; i++) {
        keys[i] = (const char*)d + p;
        p += strlen(keys[i]) + 1;
    }
    p = 12 + pool + 4 * (size_t)n + 4;
    int got = 0;
    for (; got < n; got++) {
        const size_t len = u32(lengths + 4 * got);
        if (p + 2 * len + 2 > end) break;
        values[got] = d + p;
        const int placeholder = !strncmp(keys[got], "EMB_", 4) && len && u16(d + p) == '?';
        p += 2 * len + 2;
        if (placeholder) { /* an embedded string's row holds question marks; its text follows */
            values[got] = d + p;
            while (p + 1 < end && (d[p] || d[p + 1])) p += 2;
            p += 2;
        }
    }
    g_strings[g_ntables].keys = keys;
    g_strings[g_ntables].values = values;
    int* hash = g_strings[g_ntables].hash = malloc(32768 * sizeof *hash); memset(hash, 255, 32768 * sizeof *hash);
    for (int i = 0; i < got; i++) { uint32_t h = key_hash(keys[i]) & 32767; while (hash[h] >= 0 && strcmp(keys[hash[h]], keys[i])) h = (h + 1) & 32767; if (hash[h] < 0) hash[h] = i; }
    g_strings[g_ntables++].n = got;
    say("menu strings %s: %d of %d", table, got, n);
}
/* a key's text as character codes; the key itself when no table has it */
static int localised(const char* key, uint16_t* out, int max) {
    int n = 0;
    for (int t = 0; t < g_ntables; t++)
        for (uint32_t h = key_hash(key) & 32767, i; (int)(i = g_strings[t].hash[h]) >= 0; h = (h + 1) & 32767)
            if (!strcmp(g_strings[t].keys[i], key)) {
                for (const uint8_t* p = g_strings[t].values[i]; n < max - 1 && (p[0] || p[1]); p += 2) out[n++] = u16(p);
                out[n] = 0;
                return n;
            }
    for (; n < max - 1 && key[n]; n++) out[n] = (uint8_t)key[n];
    out[n] = 0;
    return n;
}

/* ---- the component tree ---- */
enum { N_CONTAINER, N_LIST, N_FOCUS, N_IMAGE, N_TEXT, N_GEOMETRY, N_MASK };
#define TEXT_MAX 1024 /* the Freestyle rules are the longest */
enum { C_VISIBLE, C_FOCUSED, C_FOCUSABLE, C_ENABLED };
enum { CH_X, CH_Y, CH_SX, CH_SY, CH_R, CH_G, CH_B, CH_A, CHANNELS };

typedef struct { float t; unsigned has; float v[CHANNELS]; } key;
typedef struct { char* target; int nrefs; char** refs; int nkeys; key* keys; } track;
typedef struct { char* name; float length; int ntracks; track* tracks; } anim;

typedef struct node {
    int type;
    char* name;
    struct node* parent;
    int nkids;
    struct node** kids;
    float x, y, w, h, px, py, rot;
    int visible, focused, focusable, enabled, list_index;
    unsigned has_color;
    float color[4][4];
    material mat;
    int mirror_x, mirror_y;
    font* font;
    float text_height, line_spacing;
    int resize, wrap, scroll;
    float desaturation;
    float tile; /* > 0: the picture repeats every `tile` pixels, starting at tile_from */
    float tile_from;
    uint8_t* fade; /* a mask that fades: its strength in 64 columns */
    uint16_t text[TEXT_MAX];
    char* key_map;
    int ntri;
    float* tri;          /* geometry: x, y, r, g, b, a a vertex */
    int nanims;
    anim* anims;
    float ax, ay, asx, asy, ac[4]; /* the animated offsets, scale and colour */
} node;

typedef struct { node* root; int nplaying; struct { const anim* a; node* scope; float t; int loop; } playing[48]; } layer;

static const char* str_of(const fmt_bxml* d, int n) {
    fmt_bxml_value v;
    return fmt_bxml_node_value(d, n, &v) == 0 && v.kind == FMT_BX_STRING ? v.str : "";
}
static const char* prop(const fmt_bxml* d, int n, const char* tag) {
    const int c = fmt_bxml_find_child(d, n, tag);
    return c < 0 ? NULL : str_of(d, c);
}
/* a property as numbers, whether stored typed or as "a, b, c" */
static int numbers(const fmt_bxml* d, int n, float* out, int max) {
    fmt_bxml_value v;
    if (n < 0 || fmt_bxml_node_value(d, n, &v)) return 0;
    int got = 0;
    if (v.kind == FMT_BX_STRING) {
        const char* s = v.str;
        while (got < max && *s) {
            char* e;
            const float f = strtof(s, &e);
            if (e == s) break;
            out[got++] = f;
            s = e;
            while (*s == ',' || *s == ' ') s++;
        }
    } else if (v.data) {
        const int per = fmt_bxml_elem_size(v.kind) / 4;
        for (uint32_t i = 0; i < v.count * (uint32_t)(per > 0 ? per : 0) && got < max; i++)
            out[got++] = v.kind == FMT_BX_FLOAT || v.kind >= FMT_BX_VEC4 && v.kind != FMT_BX_BOOL ? f32(v.data + 4 * i) : (float)(int)u32(v.data + 4 * i);
    }
    return got;
}
static float number(const fmt_bxml* d, int n, const char* tag, float def) {
    float f;
    return numbers(d, fmt_bxml_find_child(d, n, tag), &f, 1) == 1 ? f : def;
}
static float attr_number(const fmt_bxml* d, int n, const char* name, float def) {
    const char* s = fmt_bxml_attr_str(d, n, name);
    return s ? (float)atof(s) : fmt_bxml_attr_f32(d, n, name, def);
}
static int boolean(const fmt_bxml* d, int n, const char* tag, int def) {
    const int c = fmt_bxml_find_child(d, n, tag);
    if (c < 0) return def;
    const char* s = str_of(d, c);
    if (*s) return !strcasecmp(s, "true");
    float f;
    return numbers(d, c, &f, 1) == 1 ? f != 0 : def;
}

static void parse_anim(const fmt_bxml* d, int n, anim* a) {
    const char* name = fmt_bxml_attr_str(d, n, "name");
    a->name = strdup(name ? name : "");
    a->length = attr_number(d, n, "length", 0);
    a->tracks = calloc((size_t)fmt_bxml_child_count(d, n) + 1, sizeof *a->tracks);
    for (int i = 0; i < fmt_bxml_child_count(d, n); i++) {
        const int c = fmt_bxml_child(d, n, i);
        track* t = &a->tracks[a->ntracks++];
        const char* target = fmt_bxml_attr_str(d, c, "targetComponent");
        t->target = strdup(target ? target : ".");
        const int kids = fmt_bxml_child_count(d, c);
        t->refs = calloc((size_t)kids + 1, sizeof *t->refs);
        t->keys = calloc((size_t)kids + 1, sizeof *t->keys);
        for (int k = 0; k < kids; k++) {
            const int q = fmt_bxml_child(d, c, k);
            if (!strcmp(fmt_bxml_tag(d, q), "AnimationReference")) t->refs[t->nrefs++] = strdup(str_of(d, q));
            if (strcmp(fmt_bxml_tag(d, q), "KeyFrame")) continue;
            key* y = &t->keys[t->nkeys++]; /* the file's keys are in time order */
            y->t = attr_number(d, q, "keyFrameIndex", 0);
            for (int j = 0; j < fmt_bxml_child_count(d, q); j++) {
                const int ch = fmt_bxml_child(d, q, j);
                static const char* const names[CHANNELS] = {"position_x", "position_y", "scale_x", "scale_y", "color_r", "color_g", "color_b", "color_a"};
                const char* type = fmt_bxml_attr_str(d, ch, "type");
                for (int m = 0; type && m < CHANNELS; m++)
                    if (!strcmp(type, names[m]) && numbers(d, ch, &y->v[m], 1) == 1) y->has |= 1u << m;
            }
        }
    }
}

static float half(uint16_t h) {
    const int e = (h >> 10) & 31, m = h & 1023;
    const float v = e ? ldexpf((float)(m + 1024), e - 25) : ldexpf((float)m, -24);
    return h & 0x8000 ? -v : v;
}
/* "icongeom": a triangle list with a colour a vertex, in its own box, centred: the gradients */
static void geometry(node* n, const char* name) {
    fmt_buf b = {0};
    if (!name || !read_asset(find(name, "icongeom"), &b) || b.size < 33) { fmt_buf_free(&b); return; }
    const int count = u16(b.data + 20);
    const float gw = f32(b.data + 8), gh = f32(b.data + 12);
    if (33 + 12 * (size_t)count == b.size && gw > 0 && gh > 0) {
        n->tri = malloc((size_t)count * 6 * sizeof *n->tri);
        for (int i = 0; i < count; i++) {
            const uint8_t* p = b.data + 33 + 12 * i;
            const uint32_t c = u32(p + 8);
            float* o = n->tri + 6 * i;
            o[0] = (half(u16(p)) / gw + 0.5f) * n->w; o[1] = (half(u16(p + 2)) / gh + 0.5f) * n->h;
            o[2] = ((c >> 16) & 255) / 255.0f; o[3] = ((c >> 8) & 255) / 255.0f; o[4] = (c & 255) / 255.0f; o[5] = (c >> 24) / 255.0f;
        }
        n->ntri = count;
    }
    fmt_buf_free(&b);
}

static int width_of(const font* f, const uint16_t* s, int len) {
    int w = 0, first = 1;
    for (int i = 0; i < len; i++) {
        const glyph* g = glyph_of(f, s[i]);
        if (!g) continue;
        if (!first) w += (int)f->spacing + g->left;
        w += g->w + g->right;
        first = 0;
    }
    return w;
}
static void text_resize(node* n) {
    if (!n->font || !n->resize) return;
    int len = 0;
    while (n->text[len]) len++;
    n->w = width_of(n->font, n->text, len) * n->text_height / n->font->size;
    n->h = n->text_height;
}
static void set_text(node* n, const char* k) {
    localised(k, n->text, TEXT_MAX);
    text_resize(n);
}

static node* build(const fmt_bxml* d, int at, node* parent) {
    node* n = calloc(1, sizeof *n);
    const char* type = fmt_bxml_attr_str(d, at, "type");
    if (!type) type = "";
    /* a HUD part of the game's own class (MXUIPlayerRankComponent, ...) draws as the class it is built on */
    const char* base = g_extra_package ? fmt_bxml_attr_str(d, at, "baseType") : NULL;
    if (base && !strncmp(type, "MXUI", 4) && strcmp(type, "MXUIStreamableImageIcon")) type = base;
    n->type = !strcmp(type, "UIImageComponent") || !strcmp(type, "MXUIStreamableImageIcon") ? N_IMAGE : !strcmp(type, "UITextComponent") || !strcmp(type, "UIScrollingTextComponent") || !strcmp(type, "UINumberComponent") ? N_TEXT
            : !strcmp(type, "UIIconGeometryComponent") ? N_GEOMETRY : !strcmp(type, "UIFocusContainer") ? N_FOCUS
            : !strcmp(type, "UIListContainer") || !strcmp(type, "UIDynamicList") || !strcmp(type, "UIScrollingDynamicListContainer") ? N_LIST
            : !strcmp(type, "UIMaskContainer") ? N_MASK : N_CONTAINER;
    n->parent = parent;
    const char* s = prop(d, at, "Name");
    n->name = strdup(s ? s : type);
    float v[4] = {0};
    if (numbers(d, fmt_bxml_find_child(d, at, "Position"), v, 2) == 2) { n->x = v[0]; n->y = v[1]; }
    if (numbers(d, fmt_bxml_find_child(d, at, "Size"), v, 2) == 2) { n->w = v[0]; n->h = v[1]; }
    /* the pivot: where Position is in the Size box */
    if ((s = prop(d, at, "Justification")) != NULL) {
        if (strstr(s, "Right")) n->px = 1;
        if (strstr(s, "Bottom")) n->py = 1;
        if (!strcmp(s, "Center")) n->px = n->py = 0.5f;
    }
    if ((s = prop(d, at, "HorizontalJustification")) != NULL) n->px = !strcmp(s, "Right") ? 1 : !strcmp(s, "Center") ? 0.5f : 0;
    if ((s = prop(d, at, "VerticalJustification")) != NULL) n->py = !strcmp(s, "Bottom") ? 1 : !strcmp(s, "Center") ? 0.5f : 0;
    n->rot = number(d, at, "RotationZ", 0);
    n->visible = boolean(d, at, "Visible", 1);
    n->focused = boolean(d, at, "Focused", 0);
    n->focusable = boolean(d, at, "Focusable", 1);
    n->enabled = boolean(d, at, "Enabled", 1);
    n->list_index = (int)number(d, at, "FocusedComponentIndex", 0);
    if (n->list_index < 0) n->list_index = 0;
    n->desaturation = number(d, at, "DesaturationLevel", 0) / 255;
    if (n->type == N_MASK) {
        const char* kind = prop(d, at, "MaskType");
        const char* m = prop(d, at, "MaskingTexture");
        if (kind && m && !strcmp(kind, "TextureMask")) { fmt_buf f = {0}; if (read_asset(find(m, "maskrow"), &f)) n->fade = f.data; }
    }
    static const char* const colors[4] = {"VisibleColor", "FocusedColor", "FocusableColor", "EnabledColor"};
    for (int c = 0; c < 4; c++) {
        const int q = fmt_bxml_find_child(d, at, colors[c]);
        v[3] = 255;
        if (q >= 0 && numbers(d, q, v, 4) >= 3) {
            n->has_color |= 1u << c;
            for (int i = 0; i < 4; i++) n->color[c][i] = v[i] / 255;
        }
    }
    n->ac[0] = n->ac[1] = n->ac[2] = n->ac[3] = n->asx = n->asy = 1;
    if (n->type == N_IMAGE) {
        if ((s = prop(d, at, "VisibleMaterial")) != NULL && !prop(d, at, "Video")) n->mat = material_named(s);
        n->mirror_x = boolean(d, at, "MirrorX", 0);
        n->mirror_y = boolean(d, at, "MirrorY", 0);
        if ((s = prop(d, at, "KeyMap")) != NULL) n->key_map = strdup(s);
    }
    if (n->type == N_TEXT) {
        if ((s = prop(d, at, "VisibleFont")) != NULL) n->font = font_named(s);
        n->text_height = number(d, at, "TextHeight", -1);
        if (n->text_height <= 0) n->text_height = n->font ? n->font->size : 32;
        n->line_spacing = number(d, at, "LineSpacing", 0);
        n->resize = boolean(d, at, "ResizeToText", 1);
        n->wrap = boolean(d, at, "AllowWordWrap", 0);
        const char* direction = prop(d, at, "ScrollDirection");
        n->scroll = direction && !strcmp(direction, "Vertical");
        s = prop(d, at, "LocalizationKey");
        if (s && strncmp(s, "DYN_", 4) && strncmp(s, "EMB_", 4) && strcmp(s, "STR_EMPTY")) set_text(n, s);
    }
    if (n->type == N_GEOMETRY) geometry(n, prop(d, at, "IconGeometry"));
    n->kids = calloc((size_t)fmt_bxml_child_count(d, at) + 1, sizeof *n->kids);
    n->anims = calloc((size_t)fmt_bxml_child_count(d, at) + 1, sizeof *n->anims);
    for (int i = 0; i < fmt_bxml_child_count(d, at); i++) {
        const int c = fmt_bxml_child(d, at, i);
        if (!strcmp(fmt_bxml_tag(d, c), "UIComponent")) n->kids[n->nkids++] = build(d, c, n);
        else if (!strcmp(fmt_bxml_tag(d, c), "CompositeAnimation")) parse_anim(d, c, &n->anims[n->nanims++]);
    }
    return n;
}

static layer* layer_load(const char* name) {
    fmt_buf b = {0};
    layer* l = calloc(1, sizeof *l);
    if (read_asset(find(name, "uicmpnt"), &b) && b.size > 36 && 36 + (size_t)u32(b.data + 32) <= b.size) {
        fmt_bxml* d = fmt_bxml_parse(b.data, 36 + u32(b.data + 32));
        if (d) l->root = build(d, 0, NULL);
        fmt_bxml_free(d);
    }
    fmt_buf_free(&b);
    if (!l->root) { say("menu layer %s not read", name); l->root = calloc(1, sizeof *l->root); l->root->name = strdup(name); }
    return l;
}

static node* named(node* n, const char* name) {
    if (!strcmp(n->name, name)) return n;
    for (int i = 0; i < n->nkids; i++) {
        node* k = named(n->kids[i], name);
        if (k) return k;
    }
    return NULL;
}
static node* path(node* n, const char* p) {
    while (n && *p) {
        const char* e = strchr(p, '/');
        const size_t len = e ? (size_t)(e - p) : strlen(p);
        if (len == 2 && !memcmp(p, "..", 2)) n = n->parent ? n->parent : n;
        else if (len && !(len == 1 && *p == '.')) {
            node* k = NULL;
            for (int i = 0; i < n->nkids && !k; i++)
                if (strlen(n->kids[i]->name) == len && !memcmp(n->kids[i]->name, p, len)) k = n->kids[i];
            n = k;
        }
        p += len + (e ? 1 : 0);
    }
    return n;
}

/* ---- animation ---- */
static void play(layer* l, const char* name, node* scope);
static void apply(layer* l, const anim* a, node* scope, float t, int start) {
    for (int i = 0; i < a->ntracks; i++) {
        const track* r = &a->tracks[i];
        node* n = path(scope, r->target);
        if (!n && scope != l->root) n = path(l->root, r->target);
        if (!n) continue;
        if (start)
            for (int k = 0; k < r->nrefs; k++) play(l, r->refs[k], n);
        if (!r->nkeys) continue;
        const key *k0 = &r->keys[0], *k1 = k0;
        float u = 0;
        for (int k = 0; k < r->nkeys; k++) {
            if (r->keys[k].t <= t) k0 = k1 = &r->keys[k];
            else { k1 = &r->keys[k]; u = k1->t > k0->t ? (t - k0->t) / (k1->t - k0->t) : 0; break; }
        }
        float* to[CHANNELS] = {&n->ax, &n->ay, &n->asx, &n->asy, &n->ac[0], &n->ac[1], &n->ac[2], &n->ac[3]};
        for (int c = 0; c < CHANNELS; c++)
            if (k0->has & 1u << c) *to[c] = k1->has & 1u << c ? k0->v[c] + (k1->v[c] - k0->v[c]) * u : k0->v[c];
    }
}
static void stop(layer* l, const char* name, const node* scope) {
    for (int i = 0; i < l->nplaying; i++)
        if (l->playing[i].scope == scope && !strcmp(l->playing[i].a->name, name)) l->playing[i--] = l->playing[--l->nplaying];
}
static float play_loop(layer* l, const char* name, node* scope, int loop) {
    for (int i = 0; i < scope->nanims; i++)
        if (!strcmp(scope->anims[i].name, name)) {
            stop(l, name, scope);
            if (l->nplaying < 48) {
                l->playing[l->nplaying].a = &scope->anims[i];
                l->playing[l->nplaying].scope = scope;
                l->playing[l->nplaying].t = 0;
                l->playing[l->nplaying].loop = loop;
                l->nplaying++;
            }
            apply(l, &scope->anims[i], scope, 0, 1);
            return scope->anims[i].length;
        }
    return 0;
}
static void play(layer* l, const char* name, node* scope) { play_loop(l, name, scope, 0); }
static void tick(layer* l, float dt) {
    const int n = l->nplaying; /* what starts now begins at the next picture */
    for (int i = 0; i < n && i < l->nplaying; i++) {
        const anim* a = l->playing[i].a;
        float t = l->playing[i].t + (dt < 0.1f ? dt : 0.1f);
        apply(l, a, l->playing[i].scope, t < a->length ? t : a->length, 0);
        if (t >= a->length) {
            if (l->playing[i].loop) t = 0;
            else { l->playing[i] = l->playing[--l->nplaying]; i--; continue; }
        }
        l->playing[i].t = t;
    }
}

#include "draw.inc"

static void line(const node* n, const xform* m, const float color[4], const uint16_t* t, int len, float x, float top) {
    const float s = n->text_height / n->font->size;
    int first = 1;
    for (int i = 0; i < len; i++) {
        const glyph* g = glyph_of(n->font, t[i]);
        if (!g) continue;
        if (!first) x += (n->font->spacing + g->left) * s;
        const float y = top + (n->font->size - g->bottom - g->h) * s;
        if (g->w > 0 && g->h > 0) quad(m, n->font->tex, x, y, x + g->w * s, y + g->h * s, g->u0, g->v0, g->u1, g->v1, color);
        x += (g->w + g->right) * s;
        first = 0;
    }
}
static void text_draw(const node* n, const xform* m, const float color[4]) {
    g_desat = 0;
    const float s = n->text_height / n->font->size;
    int start[24], len[24], lines = 0, i = 0;
    while (lines < 24) {
        int end = i, fit = 0;
        for (;;) {
            /* the next word */
            int w = end;
            while (n->text[w] && n->text[w] != '\n' && (w == end || n->text[w] != ' ')) w++;
            if (n->wrap && fit && width_of(n->font, n->text + i, w - i) * s > n->w) break;
            end = w;
            fit = 1;
            if (!n->text[w] || n->text[w] == '\n') break;
        }
        start[lines] = i;
        len[lines++] = end - i;
        if (!n->text[end]) break;
        i = end + 1;
    }
    const float block = lines * n->text_height + (lines - 1) * n->line_spacing;
    float top = n->resize ? 0 : (n->h - block) * n->py;
    if (n->scroll && block > n->h) {
        /* ScrollMode Bounce: a second's pause, two seconds down, a pause, two back */
        const float t = fmodf(g_clock, 6);
        const float u = t < 1 ? 0 : t < 3 ? (t - 1) / 2 : t < 4 ? 1 : 1 - (t - 4) / 2;
        top = -(block - n->h) * u * u * (3 - 2 * u);
    }
    for (int k = 0; k < lines; k++) {
        const float x = n->resize && lines == 1 ? 0 : (n->w - width_of(n->font, n->text + start[k], len[k]) * s) * n->px;
        line(n, m, color, n->text + start[k], len[k], x, top + k * (n->text_height + n->line_spacing));
    }
}

static const node* g_scene_node;
static void (*g_scene)(void); /* a 3D picture drawn where g_scene_node is */
static void draw(const node* n, const xform* parent, const float mul[4], int focus) {
    if (!n->visible) return;
    if (n == g_scene_node && g_scene) { flush(); g_scene(); return; }
    /* scale about the box's top-left (the authored position keys compensate), rotation about the pivot */
    float cs = 1, sn = 0; if (n->rot != 0) cs = cosf(n->rot * (3.14159265f / 180)), sn = sinf(n->rot * (3.14159265f / 180));
    const float ax = n->x + n->ax + n->px * n->w * (n->asx - 1), ay = n->y + n->ay + n->py * n->h * (n->asy - 1);
    const float a = cs * n->asx, b = sn * n->asx, c = -sn * n->asy, d = cs * n->asy;
    const float ox = ax - (a * n->px * n->w + c * n->py * n->h), oy = ay - (b * n->px * n->w + d * n->py * n->h);
    const xform m = {parent->a * a + parent->c * b, parent->b * a + parent->d * b, parent->a * c + parent->c * d, parent->b * c + parent->d * d,
                     parent->a * ox + parent->c * oy + parent->x, parent->b * ox + parent->d * oy + parent->y};
    float tint[4], color[4] = {1, 1, 1, 1};
    for (int i = 0; i < 4; i++) tint[i] = mul[i] * n->ac[i];
    const float* state = focus && n->has_color & 1u << C_FOCUSED ? n->color[C_FOCUSED] : n->focusable && n->has_color & 1u << C_FOCUSABLE ? n->color[C_FOCUSABLE]
                       : n->enabled && n->has_color & 1u << C_ENABLED ? n->color[C_ENABLED] : n->has_color & 1u << C_VISIBLE ? n->color[C_VISIBLE] : color;
    for (int i = 0; i < 4; i++) color[i] = state[i] * tint[i];
    if (n->type == N_IMAGE && n->mat.tex && color[3] > 0.002f) {
        g_desat = n->desaturation;
        if (n->tile > 0) {
            for (float x = fmodf(n->tile_from, n->tile) - n->tile; x < n->w; x += n->tile)
                quad(&m, n->mat.tex, x, 0, x + n->tile, n->h, n->mat.u0, n->mat.v0, n->mat.u1, n->mat.v1, color);
        } else
        quad(&m, n->mat.tex, 0, 0, n->w, n->h, n->mirror_x ? n->mat.u1 : n->mat.u0, n->mirror_y ? n->mat.v1 : n->mat.v0,
             n->mirror_x ? n->mat.u0 : n->mat.u1, n->mirror_y ? n->mat.v0 : n->mat.v1, color);
    } else if (n->type == N_GEOMETRY && n->tri && color[3] > 0.002f) {
        triangles(&m, n->tri, n->ntri, color);
    } else if (n->type == N_TEXT && n->font && color[3] > 0.002f) {
        text_draw(n, &m, color);
    }
    if (n->type == N_MASK && !g_masked && n->w > 0 && n->h > 0) {
        const float x1 = m.a * n->w + m.x, y1 = m.d * n->h + m.y;
        g_box[0] = fminf(m.x, x1); g_box[1] = fminf(m.y, y1); g_box[2] = fmaxf(m.x, x1); g_box[3] = fmaxf(m.y, y1); g_fade = n->fade; g_masked = 1;
        for (int i = 0; i < n->nkids; i++) draw(n->kids[i], &m, tint, focus);
        g_masked = 0; return;
    }
    for (int i = 0; i < n->nkids; i++) {
        const int f = n->type == N_LIST ? focus && i == n->list_index : n->type == N_FOCUS ? focus : focus && n->kids[i]->focused;
        draw(n->kids[i], &m, tint, f);
    }
}
static void draw_layer(const layer* l) {
    const xform screen = {1, 0, 0, 1, 0, 0};
    const float white[4] = {1, 1, 1, 1};
    draw(l->root, &screen, white, 1);
}

/* over whatever is already drawn */
static void overlay_begin(void) { gfx_flat(); g_nrun = 0; g_bound = 0; g_desat = 0; }
static void begin(void) { overlay_begin(); }
static void ui_overlay_done(void) {}
void ui_done(void) {
    sfx_menu_music(0);
}

static layer* g_pause;
#include "ui_pages.inc"
static void preview_draw(void) {
    if (g_page == P_GARAGE) preview_draw_camera(g_cam, 1);
    else if (g_page == P_RIDER) preview_draw_camera(g_cam, 2);
    else if (g_page == P_RIDES || g_page == P_PARTS) preview_draw_camera(g_cam, 3);
    else preview_draw_camera(SELECT_CAMERA, 0);
}
#include "ui_pause.inc"
#include "ui_hud.inc"
#include "ui_results.inc"
#include "ui_challenge.inc"
#include "ui_replays.inc"

static int g_start_at_menu;
void ui_start_at_menu(void) { if (!g_start_at_menu) g_start_at_menu = 1; }
void ui_start_at_replays(void) { g_start_at_menu = 3; }
void ui_start_at_career(int series, int place) { g_start_at_menu = 2; g_won_series = series; g_won_place = place; }
static int base_load(void) {
    g_width = 960; g_height = 544; g_in = fmt_install_open("");
    if (!g_in || !fmt_install_db(g_in, "MXUI")) return 0;
    strings_load("FrontEnd.ENG", "MXRaven_Default_Strings"); strings_load("Shared.ENG", "MXTables_Default_StoreProducts"); strings_dlc(); return 1;
}
/* the race's own process: only what a race shows */
int ui_load_race(const choice_file* c) {
    if (!base_load()) return 0;
    g_background = layer_load("Background01.lyr"); g_legend = layer_load("ButtonLegend.lyr"); g_header = layer_load("Header.lyr"); g_loading = layer_load("LoadingScreen.lyr");
    pause_load(); results_load(); ui_hud_load(c->ev.series && c->ev.format == SERIES_OUTRUN ? "Outrun" : c->ev.challenge[0] ? c->ev.challenge : c->ev.activity); if (!strcmp(c->ev.activity, "FreeRide") && !c->ev.challenge[0]) ui_no_restart(); intro_load(c->ev.challenge[0] ? "" : c->title, c->place, strcmp(c->ev.activity, "FreeRide") != 0); return 1;
}
int ui_load(const char* game_dir, int width, int height) {
    if (!base_load()) return 0;
    sfx_load(g_in, game_dir);
    sfx_menu_music(1);
    if (!events_load(g_in)) say("no event tables");
    events_profile(DIR "profile.txt"); { FILE* f = fopen(DIR "medals_new", "r"); if (f) fclose(f); events_medals_back(f != NULL); if (f) remove(DIR "medals_new"); }
    g_background = layer_load("Background01.lyr");
    g_title = layer_load("Title.lyr");
    g_menu = layer_load("MainMenu.lyr");
    g_legend = layer_load("ButtonLegend.lyr");
    g_header = layer_load("Header.lyr");
    g_loading = layer_load("LoadingScreen.lyr");
    g_events = layer_load("EventSelect.lyr");
    g_locations = layer_load("LocationSelect.lyr");
    vehicle_load();
    garage_load();
    career_load();
    options_load();
    online_load_pages();
    replays_load();
    g_scene_node = g_target;
    g_scene = preview_draw;
    node* row = named(g_events->root, "Event Select List");
    node* places = named(g_locations->root, "Location Select List");
    if (!row || !row->nkids || !places || !places->nkids) return 0;
    posters_init(&g_event_row, row);
    posters_init(&g_location_row, places);
    /* Background.lua: Loop1, again when it ends */
    play_loop(g_background, "Loop1", g_background->root, 1);
    /* Title.lua: without its Bink video, the image the video hands over to */
    node* video = named(g_title->root, "Title Video");
    if (video) video->visible = 0;
    glyph_for(named(g_title->root, "Button"), "Xenon_Controller_Button_7");
    g_list = named(g_menu->root, "Main Menu List");
    if (g_list) g_list->list_index = 0;
    if (g_start_at_menu == 2 && g_won_series && events_career_settle(g_won_series, g_won_place, &g_won)) enter(P_REWARDS);
    else enter(g_start_at_menu == 3 ? P_REPLAYS : g_start_at_menu == 2 ? P_CAREER : g_start_at_menu ? P_MENU : P_TITLE);
    return 1;
}

#include "ui_lot.inc"
#include "ui_frame.inc"
