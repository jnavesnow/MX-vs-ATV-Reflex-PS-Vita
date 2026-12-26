/* The vehicle and rider, read from the player's own install with the core's readers (fmt_*) and drawn with the game's
 * pose. Which packages make them up, how a binding finds its material and how each piece follows the pose are as the Unity
 * front end has them (ReflexRiderModel.cs, ReflexBikeModel.cs, ReflexVehicleMaterials.cs). Lighting here is a stand-in. */
#define _GNU_SOURCE
#include <math.h>
#include <GLES2/gl2.h>
#include <android/log.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include "exposure.h"
#include "fmt_db.h"
#include "fmt_material.h"
#include "fmt_model.h"
#include "fmt_texture.h"
#include "events.h"
#include "screens.h"
#include "models.h"
#include "settings.h"

#define say(...) __android_log_print(ANDROID_LOG_INFO, "rxview", __VA_ARGS__)
#define MAXBONES 72
#define MAXPIECES 256 /* with the simpler levels a model has two or three sets */

typedef struct { float pos[3], nrm[3], uv[2]; uint8_t bone[4], weight[4]; } mvert;
typedef struct {
    GLuint vbo, ibo, tex;
    int nindex, alpha, skinned;
    int nbones, node[MAXBONES]; /* the pose node of each matrix */
    float local[MAXBONES][16];  /* vertex -> that node's space (row vectors) */
    int part;
    float tint[4]; /* a[3]: the texture is a combo map, coloured by tint[0..2] times its red */
    float from, until; /* drawn at camera distances from..until (until 0: no limit); the model's own levels of detail */
} piece;
static piece g_bike[MAXPIECES], g_rider[MAXPIECES];
static int g_nbike, g_nrider;
static int g_stashed; /* the other riders' pieces hold textures: the cache is not emptied while they do */
static GLuint g_prog;
static GLint g_uvp, g_ub, g_ualpha, g_utint, g_ulamp;
static const float RACE_LAMP[4] = {0.2925f, 0.52f, 0.2275f, 0.45f}; /* direction times strength, and the fill */
static float g_lamp[4] = {0.2925f, 0.52f, 0.2275f, 0.45f};
static int g_dxt;
static fmt_install* g_in;

/* ---- matrices, row-major, row vectors ---- */
static void mul(const float a[16], const float b[16], float out[16]) {
    float r[16];
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++) r[i * 4 + j] = a[i * 4] * b[j] + a[i * 4 + 1] * b[4 + j] + a[i * 4 + 2] * b[8 + j] + a[i * 4 + 3] * b[12 + j];
    memcpy(out, r, sizeof r);
}
static void identity(float m[16]) { memset(m, 0, 64); m[0] = m[5] = m[10] = m[15] = 1; }
static void inverse(const float m[16], float o[16]) { /* affine */
    const float a = m[0], b = m[1], c = m[2], d = m[4], e = m[5], f = m[6], g = m[8], h = m[9], i = m[10];
    const float det = a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g);
    const float k = det != 0 ? 1 / det : 0;
    identity(o);
    o[0] = (e * i - f * h) * k; o[1] = (c * h - b * i) * k; o[2] = (b * f - c * e) * k;
    o[4] = (f * g - d * i) * k; o[5] = (a * i - c * g) * k; o[6] = (c * d - a * f) * k;
    o[8] = (d * h - e * g) * k; o[9] = (b * g - a * h) * k; o[10] = (a * e - b * d) * k;
    for (int j = 0; j < 3; j++) o[12 + j] = -(m[12] * o[j] + m[13] * o[4 + j] + m[14] * o[8 + j]);
}

/* ---- assets ---- */
static const fmt_package* package(const char* db, const char* pkg) {
    const fmt_database* d = fmt_install_db(g_in, db);
    return d ? fmt_db_package(d, pkg) : NULL;
}
static int read_asset(const fmt_asset* a, fmt_buf* out) { return a && fmt_install_read(g_in, a, out) == 0; }
int models_asset_read(const fmt_asset* a, fmt_buf* out) { return read_asset(a, out); }
static fmt_model* load_model(const fmt_package* p, const char* name) {
    fmt_buf b = {0};
    if (!p || !read_asset(fmt_package_find(p, name, "model"), &b)) return NULL;
    fmt_model* m = fmt_model_parse(b.data, b.size);
    fmt_buf_free(&b);
    return m;
}
static int load_surfaces(const fmt_package* p, const char* name, fmt_surfaces* out) {
    fmt_buf b = {0};
    const fmt_asset* a = p ? fmt_package_find(p, name, "surface") : NULL;
    for (int i = 0; p && !a && i < p->nassets; i++)
        if (!strcasecmp(p->assets[i].type, "surface")) a = &p->assets[i];
    if (!read_asset(a, &b)) return 0;
    const int ok = fmt_surfaces_parse(b.data, b.size, FMT_SURF_FALLBACK_UP, out) == 0;
    fmt_buf_free(&b);
    return ok;
}

/* the material of a binding: the longest name that is the binding or starts with it and '_', the chosen packages winning
 * ties; else the binding with its last word dropped, while more than two words remain */
typedef struct { const fmt_package* p; int chosen; } source;
static const char* plain(const char* s) { return strncasecmp(s, "HR_", 3) ? s : s + 3; }
static const fmt_asset* material_of(const char* binding, const source* src, int nsrc) {
    char name[128];
    snprintf(name, sizeof name, "%s", plain(binding));
    for (;;) {
        const fmt_asset* best = NULL;
        size_t best_len = 0, len = strlen(name);
        int best_chosen = 0;
        for (int s = 0; s < nsrc; s++)
            for (int i = 0; src[s].p && i < src[s].p->nassets; i++) {
                const fmt_asset* a = &src[s].p->assets[i];
                const char* n = plain(a->name);
                if (strcasecmp(a->type, "material") || strncasecmp(n, name, len) || (n[len] && n[len] != '_')) continue;
                if (!best || strlen(n) > best_len || (strlen(n) == best_len && src[s].chosen && !best_chosen)) { best = a; best_len = strlen(n); best_chosen = src[s].chosen; }
            }
        if (best) return best;
        int words = 1;
        for (const char* c = name; *c; c++) words += *c == '_';
        char* u = strrchr(name, '_');
        if (!u || words <= 2) return NULL;
        *u = 0;
    }
}

static struct { char key[160]; GLuint tex; } g_tex[1024];
static int g_ntex;
static GLuint texture(const fmt_asset* a) {
    const unsigned screen = screens_texture(a->name); /* a video screen's target has no pixels of its own */
    if (screen) return screen;
    char key[160];
    snprintf(key, sizeof key, "%s/%s/%s", a->package->database->name, a->package->name, a->name);
    for (int i = 0; i < g_ntex; i++)
        if (!strcmp(g_tex[i].key, key)) return g_tex[i].tex;
    fmt_buf b = {0};
    fmt_texture t;
    if (!read_asset(a, &b) || fmt_texture_parse(b.data, b.size, &t)) { fmt_buf_free(&b); return 0; }
    GLuint id = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    const int pot = !(t.width & (t.width - 1)) && !(t.height & (t.height - 1));
    const int dxt = t.format == FMT_TEX_DXT1 ? 0x83F1 : t.format == FMT_TEX_DXT3 ? 0x83F2 : t.format == FMT_TEX_DXT5 ? 0x83F3 : 0;
    int levels = 0;
    /* a full chain goes to 1 x 1; GLES2 samples black from a short one, so then only level 0 is used */
    const int full = pot && (1 << (t.levels - 1)) >= (t.width > t.height ? t.width : t.height);
    for (int l = 0; l < t.levels && l < 16 && (l == 0 || full); l++, levels++) {
        const fmt_tex_mip* m = &t.mips[l];
        if (dxt && g_dxt)
            glCompressedTexImage2D(GL_TEXTURE_2D, l, (GLenum)dxt, m->width, m->height, 0, (GLsizei)m->bytes, t.data + m->offset);
        else {
            uint8_t* px = malloc((size_t)m->width * m->height * 4);
            if (fmt_texture_decode_rgba8(&t, l, 0, px) == 0) glTexImage2D(GL_TEXTURE_2D, l, GL_RGBA, m->width, m->height, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
            free(px);
        }
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, levels > 1 ? GL_LINEAR_MIPMAP_NEAREST : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, pot ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, pot ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    fmt_buf_free(&b);
    if (g_ntex < 1024) { snprintf(g_tex[g_ntex].key, sizeof g_tex[0].key, "%s", key); g_tex[g_ntex++].tex = id; }
    return id;
}


/* The eyelashes' picture is not a colour: the game's program (30secGirl_Eyelash) takes the lash's darkness from red and
 * its shape from green. Unpacked into an ordinary picture with its cut-out. */
static GLuint lash_texture(const fmt_asset* a) {
    static GLuint id;
    static char made[160];
    char key[160];
    snprintf(key, sizeof key, "%s/%s", a->package->name, a->name);
    if (id && !strcmp(key, made)) return id;
    fmt_buf b = {0};
    fmt_texture t;
    if (!read_asset(a, &b) || fmt_texture_parse(b.data, b.size, &t)) { fmt_buf_free(&b); return 0; }
    const size_t n = (size_t)t.width * t.height;
    uint8_t* px = malloc(n * 4);
    if (fmt_texture_decode_rgba8(&t, 0, 0, px) == 0) {
        for (size_t i = 0; i < n; i++) {
            px[4 * i + 3] = px[4 * i + 1];
            px[4 * i + 1] = px[4 * i + 2] = px[4 * i];
        }
        glGenTextures(1, &id);
        glBindTexture(GL_TEXTURE_2D, id);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, t.width, t.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        snprintf(made, sizeof made, "%s", key);
    }
    free(px);
    fmt_buf_free(&b);
    return id;
}

/* the pixel shader's own names for its samplers, from its constant table (as RfxData.cs PixelSamplers): names[register] */
static void sampler_names(const fmt_package* p, const char* shader, char names[16][64]) {
    memset(names, 0, 16 * 64);
    if (!shader || !shader[0]) return;
    const fmt_asset* a = fmt_package_find(p, shader, "shader");
    if (!a) a = fmt_db_find(p->database, shader, "shader");
    fmt_buf b = {0};
    if (!read_asset(a, &b)) return;
    const uint8_t* d = b.data;
    const long size = (long)b.size;
#define I32(at) ({ int32_t x_ = 0; const long o_ = (at); if (o_ >= 0 && o_ + 4 <= size) memcpy(&x_, d + o_, 4); x_; })
    long q = 8;
    for (int e = 0, n = I32(4); I32(0) == 2 && e < n && e < 64 && q + 8 < size; e++) {
        const int kind = I32(q), len = I32(q + 4);
        q += 8 + len;
        const int bytes = I32(q);
        const long code = q + 4;
        q = code + bytes;
        if (len <= 0 || bytes <= 0 || q > size) break;
        if (kind != 1) continue;
        for (long at = code + 4; at + 4 <= code + bytes;) {
            const uint32_t tok = (uint32_t)I32(at);
            if ((tok & 0xffff) != 0xfffe) break;
            const long words = (tok >> 16) & 0x7fff, body = at + 4;
            if (words >= 7 && body + 4 <= size && !memcmp(d + body, "CTAB", 4)) {
                const long t = body + 4;
                const int consts = I32(t + 12), info = I32(t + 16);
                for (int i = 0; i < consts && i < 64; i++) {
                    const long ci = t + info + i * 20;
                    if (ci + 20 > size) break;
                    const long name = t + I32(ci);
                    const int set = d[ci + 4] | d[ci + 5] << 8, reg = d[ci + 6] | d[ci + 7] << 8;
                    if (set == 3 && reg < 16 && name >= 0 && name < size) snprintf(names[reg], 64, "%.*s", (int)(size - name), (const char*)d + name);
                }
                at = code + bytes;
            } else at = body + words * 4;
        }
        break;
    }
#undef I32
    fmt_buf_free(&b);
}

/* the material's colour texture (and whether it tests alpha) onto the piece */
static void dress_asset(piece* pc, const fmt_asset* a, const source* src, int nsrc);
static void dress(piece* pc, const char* binding, const source* src, int nsrc) {
    const fmt_asset* a = material_of(binding, src, nsrc);
    if (!a) { say("no material for %s", binding); return; }
    dress_asset(pc, a, src, nsrc);
}
static void dress_asset(piece* pc, const fmt_asset* a, const source* src, int nsrc) {
    fmt_buf b = {0};
    if (!read_asset(a, &b)) return;
    fmt_material* m = fmt_material_parse(b.data, b.size);
    fmt_buf_free(&b);
    if (!m) return;
    uint32_t v = 0;
    pc->alpha = fmt_state_get(m->states, m->nstates, 15, &v) && v;
    if (m->ntextures > 0) {
        char names[16][64];
        sampler_names(a->package, m->pixel_shader ? m->pixel_shader : m->shader, names);
        int pick = -1;
        for (int i = 0; i < m->ntextures && i < 16; i++)
            if (strcasestr(names[i], "diffuse") || strcasestr(names[i], "tire_texture")) { pick = i; break; }
        /* these programs have no colour map: the material's colour shaded by the combo map's red (AliveBikes.cs) */
        const char* ps = m->pixel_shader ? m->pixel_shader : "";
        const char* colour = strstr(ps, "ATV_Spring") ? "usr_color" : strstr(ps, "ATV_Frame") ? "usr_frame_color" : strstr(ps, "Vehicle_Wheel") ? "usr_wheel_color" : NULL;
        const fmt_material_param* tint = pick < 0 && colour ? fmt_material_param_find(m, colour) : NULL;
        for (int i = 0; tint && pick < 0 && i < m->ntextures && i < 16; i++)
            if (strcasestr(names[i], "combo")) {
                pick = i;
                memcpy(pc->tint, tint->value, 3 * sizeof(float));
                pc->tint[3] = 1;
            }
        /* else the first that is not by its name a mask, normal or number map (ReflexBikeModel.RxMod.cs) */
        static const char* const other[] = {"SFX", "Numbers", "Mud_Noise", "NRML", "Norm", "Combo", "Fork", "namnum", "dirtmask", "Mud_WET", "_AO"};
        for (int i = 0; pick < 0 && i < m->ntextures; i++) {
            int skip = 0;
            for (unsigned k = 0; k < sizeof other / sizeof *other; k++) skip |= strcasestr(m->textures[i].name, other[k]) != NULL;
            if (i < 16) skip |= strcasestr(names[i], "light_map") || strcasestr(names[i], "ao_map");
            if (!skip) pick = i;
        }
        if (pick < 0) pick = 0;
        say("%s [%s]: %d = %s (%s)", a->name, m->pixel_shader ? m->pixel_shader : "?", pick, m->textures[pick].name, pick < 16 ? names[pick] : "");
        const char* tn = m->textures[pick].name;
        const fmt_asset* t = fmt_package_find(a->package, tn, "texture");
        if (!t) t = fmt_db_find(a->package->database, tn, "texture");
        for (int s = 0; !t && s < nsrc; s++)
            if (src[s].p) t = fmt_db_find(src[s].p->database, tn, "texture");
        if (t && m->pixel_shader && !strcmp(m->pixel_shader, "30secGirl_Eyelash")) pc->tex = lash_texture(t);
        else if (t) pc->tex = texture(t);
        else say("material %s: texture %s not found", a->name, tn);
    }
    fmt_material_free(m);
}

static fmt_material* material_open(const fmt_asset* a) {
    fmt_buf b = {0};
    if (!read_asset(a, &b)) return NULL;
    fmt_material* m = fmt_material_parse(b.data, b.size);
    fmt_buf_free(&b);
    return m;
}
/* a half-float colour (the sun's) as bytes, what is over one clipped; 0 when the texture is of another format */
static unsigned texture_hdr(const fmt_asset* a) {
    fmt_buf b = {0};
    fmt_texture t;
    unsigned id = 0;
    if (read_asset(a, &b) && !fmt_texture_parse(b.data, b.size, &t) && t.format == FMT_TEX_A16B16G16R16F) {
        const size_t n = (size_t)t.width * t.height * 4;
        const uint16_t* h = (const uint16_t*)(t.data + t.mips[0].offset);
        uint8_t* px = malloc(n);
        for (size_t i = 0; i < n; i++) {
            const int e = (h[i] >> 10) & 31, f = h[i] & 1023;
            const float v = h[i] & 0x8000 ? 0 : e == 0 ? ldexpf((float)f, -24) : ldexpf((float)(f | 1024), e - 25);
            px[i] = (uint8_t)(v > 1 ? 255 : v * 255 + 0.5f);
        }
        glGenTextures(1, &id);
        glBindTexture(GL_TEXTURE_2D, id);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, t.width, t.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        free(px);
    }
    fmt_buf_free(&b);
    return id;
}
unsigned models_material_texture(const void* material, int sampler) {
    const fmt_asset* a = material;
    fmt_material* m = material_open(a);
    unsigned id = 0;
    if (m && sampler < m->ntextures) {
        const fmt_asset* t = fmt_package_find(a->package, m->textures[sampler].name, "texture");
        if (!t) t = fmt_db_find(a->package->database, m->textures[sampler].name, "texture");
        if (t) id = texture_hdr(t);
        if (t && !id) id = texture(t);
    }
    fmt_material_free(m);
    return id;
}
void models_material_shader(const void* material, char* out, int size) {
    fmt_material* m = material_open(material);
    snprintf(out, (size_t)size, "%s", m ? m->pixel_shader ? m->pixel_shader : m->shader ? m->shader : "" : "");
    fmt_material_free(m);
}
/* as ReflexSkyProgram.cs reads them: the DEF literals, the MAD into r0.xyz (saturation) and the MAD into r0.w (luminance) */
int models_sky_program(const void* material, float scale[3], float bias[3], float lum[2]) {
    const fmt_asset* own = material;
    fmt_material* m = material_open(material);
    const char* shader = m ? m->pixel_shader ? m->pixel_shader : m->shader : NULL;
    int found = 0;
    if (shader) {
        const fmt_asset* a = fmt_package_find(own->package, shader, "shader");
        if (!a) a = fmt_db_find(own->package->database, shader, "shader");
        fmt_buf b = {0};
        if (read_asset(a, &b) && b.size > 8) {
            const uint8_t* d = b.data;
            const long size = (long)b.size;
#define U32(at) ({ uint32_t x_ = 0; const long o_ = (at); if (o_ >= 0 && o_ + 4 <= size) memcpy(&x_, d + o_, 4); x_; })
            long q = 8;
            for (uint32_t e = 0; U32(0) == 2 && e < U32(4) && e < 64 && q + 8 < size; e++) {
                const uint32_t kind = U32(q), len = U32(q + 4);
                q += 8 + (long)len;
                const long code = q + 4, bytes = U32(q);
                q = code + bytes;
                if (bytes <= 0 || q > size) break;
                if (kind != 1 || U32(code) != 0xffff0300u) continue;
                float c[32][4] = {{0}};
                for (long at = code + 4; at + 4 <= code + bytes;) {
                    const uint32_t tok = U32(at), op = tok & 0xffff;
                    if (op == 0xffff) break;
                    const long args = op == 0xfffe ? (tok >> 16) & 0x7fff : (tok >> 24) & 15;
                    if (op == 81 && args == 5) memcpy(c[U32(at + 4) & 31], d + at + 8, 16);
                    if (op == 4 && args == 4) { /* mad dst, value, scale literal, bias literal */
                        const uint32_t mask = (U32(at + 4) >> 16) & 15, x = U32(at + 12), y = U32(at + 16);
                        float s[4], t[4];
                        for (int k = 0; k < 4; k++) {
                            s[k] = c[x & 31][(x >> (16 + 2 * k)) & 3];
                            t[k] = c[y & 31][(y >> (16 + 2 * k)) & 3];
                        }
                        if (mask == 7) { memcpy(scale, s, 12); memcpy(bias, t, 12); found |= 1; }
                        if (mask == 8) { lum[0] = s[3]; lum[1] = t[3]; found |= 2; }
                    }
                    at += 4 * (args + 1);
                }
            }
#undef U32
        }
        fmt_buf_free(&b);
    }
    fmt_material_free(m);
    return found == 3;
}
void models_material_vector(const void* material, const char* name, float out[4]) {
    fmt_material* m = material_open(material);
    const fmt_material_param* p = m ? fmt_material_param_find(m, name) : NULL;
    for (int i = 0; p && i < p->ncomp && i < 4; i++) out[i] = p->value[i];
    fmt_material_free(m);
}
/* D3DRS_DESTBLEND (20) of the material is ONE (2): its light adds to what is behind it */
int models_material_additive(const void* material) {
    fmt_material* m = material_open(material);
    uint32_t v = 0;
    const int add = m && fmt_state_get(m->states, m->nstates, 20, &v) && v == 2;
    fmt_material_free(m);
    return add;
}
float models_material_value(const void* material, const char* name, float fallback) {
    fmt_material* m = material_open(material);
    const fmt_material_param* p = m ? fmt_material_param_find(m, name) : NULL;
    const float v = p && p->ncomp > 0 ? p->value[p->ncomp > 3 ? 3 : p->ncomp - 1] : fallback;
    fmt_material_free(m);
    return v;
}

/* one surface into buffers. Skinned: bone slots index pc->node; node_of[] maps the model's nodes to pose nodes. */
/* The model's levels of detail as the game picks them (Model_LodForDistance: the last level whose distance is reached).
 * Without the setting only the first, at any distance. upload() stamps each piece with the range current here. */
static float g_from, g_until;
static int levels_of(const fmt_model* m) { return g_settings.model_lod && m->nlods > 1 ? m->nlods : 1; }
static void level_range(const fmt_model* m, int l, int* first, int* count) {
    g_from = l ? (float)m->lods[l].distance : 0;
    g_until = l + 1 < levels_of(m) ? (float)m->lods[l + 1].distance : 0;
    *count = m->nlods ? (int)m->lods[l].count : m->nbindings;
    *first = m->nlods ? (int)m->lods[l].first : 0;
}
static int upload(piece* pc, const fmt_surface* s, const int* node_of, const float (*inv_bind)[16]) {
    if (s->nverts <= 0 || s->nverts > 65535 || s->ntris <= 0) return 0;
    pc->from = g_from;
    pc->until = g_until;
    mvert* v = calloc((size_t)s->nverts, sizeof *v);
    for (int i = 0; i < s->nverts; i++) {
        memcpy(v[i].pos, s->pos + 3 * i, 12);
        memcpy(v[i].nrm, s->nrm + 3 * i, 12);
        memcpy(v[i].uv, s->uv0 + 2 * i, 8);
        if (!pc->skinned) { v[i].weight[0] = 255; continue; }
        for (int k = 0; k < 4; k++) {
            const int bone = s->bones[4 * i + k];
            const float w = s->weights[4 * i + k];
            if (bone < 0 || w <= 0) continue;
            const int node = node_of[bone];
            int j = 0;
            while (j < pc->nbones && pc->node[j] != node) j++;
            if (j == pc->nbones) {
                if (j == MAXBONES) continue;
                pc->node[j] = node;
                memcpy(pc->local[j], inv_bind[node], 64);
                pc->nbones++;
            }
            v[i].bone[k] = (uint8_t)j;
            v[i].weight[k] = (uint8_t)(w * 255 + 0.5f);
        }
    }
    uint16_t* idx = malloc((size_t)s->ntris * 3 * sizeof *idx);
    for (int i = 0; i < 3 * s->ntris; i++) idx[i] = (uint16_t)s->tris[i];
    glGenBuffers(1, &pc->vbo);
    glBindBuffer(GL_ARRAY_BUFFER, pc->vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)s->nverts * sizeof *v, v, GL_STATIC_DRAW);
    glGenBuffers(1, &pc->ibo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, pc->ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)s->ntris * 6, idx, GL_STATIC_DRAW);
    pc->nindex = 3 * s->ntris;
    free(v);
    free(idx);
    return 1;
}

/* ---- what is shown: a vehicle and an outfit as the tables name them (VehiclePart / RiderGear rows) ---- */
static float g_bike_rest[96][16], g_rider_rest[96][16]; /* the hierarchies' own node worlds */
static int g_bike_nodes, g_rider_nodes;
static float g_bike_floor, g_rider_floor; /* the lowest point of each in the rest pose */
static float g_bike_xmax, g_bike_zmax;    /* the vehicle's right-hand and front extremes, for Vehicle Select */
static int g_is_mx;                       /* a dirt bike: Vehicle Select stands it as the original does */
static char g_rider_name[96][48];
static int g_rider_parent[96];

/* lowers *floor to the piece's lowest vertex in the rest pose (a skinned surface in its bind pose is where it is stored) */
static void lowest(const piece* pc, const fmt_surface* s, const float (*rest)[16], float* floor) {
    float m[16];
    if (!pc->skinned) mul(pc->local[0], rest[pc->node[0]], m); /* a part off its node's placement comes back to model space */
    for (int i = 0; i < s->nverts; i++) {
        const float* v = s->pos + 3 * i;
        const float y = pc->skinned ? v[1] : v[0] * m[1] + v[1] * m[5] + v[2] * m[9] + m[13];
        if (y < *floor) *floor = y;
        if (!pc->skinned && floor == &g_bike_floor) {
            const float x = v[0] * m[0] + v[1] * m[4] + v[2] * m[8] + m[12], z = v[0] * m[2] + v[1] * m[6] + v[2] * m[10] + m[14];
            if (x > g_bike_xmax) g_bike_xmax = x;
            if (z > g_bike_zmax) g_bike_zmax = z;
        }
    }
}
static int has(const char* db, const char* pkg) { return db[0] && package(db, pkg); }
static const char* first_model(const fmt_package* p, const char* prefix) {
    for (int i = 0; p && i < p->nassets; i++)
        if (!strcasecmp(p->assets[i].type, "model") && !strcasestr(p->assets[i].name, "Hierarchy")
            && (!prefix || !strncasecmp(p->assets[i].name, prefix, strlen(prefix))))
            return p->assets[i].name;
    return NULL;
}

/* ---- the rider: MXRider_Hierarchy's nodes and the gear ---- */
static void rider_build(const int* gear, int ngear) {
    fmt_model* h = load_model(package("Rider", "Rider"), "MXRider_Hierarchy");
    if (!h) { say("rider hierarchy: %s", fmt_error()); return; }
    static float inv[96][16];
    g_rider_nodes = h->nnodes < 96 ? h->nnodes : 96;
    for (int i = 0; i < g_rider_nodes; i++) { memcpy(g_rider_rest[i], h->nodes[i].world, 64); inverse(h->nodes[i].world, inv[i]); }
    for (int i = 0; i < g_rider_nodes; i++) {
        snprintf(g_rider_name[i], sizeof g_rider_name[i], "%s", h->nodes[i].name);
        g_rider_parent[i] = h->nodes[i].parent < i ? h->nodes[i].parent : -1;
    }
    static const int order[] = {3, 1, 2, 4, 9, 11}; /* jersey, helmet, goggles, boots, chest protector, neck brace */
    gar_item skin = {0}, items[24];
    int n = 0;
    snprintf(skin.mat_db, sizeof skin.mat_db, "Rider_Skin_Materials");
    snprintf(skin.mat_pkg, sizeof skin.mat_pkg, "Rider_Skin_White");
    for (int i = 0; i < ngear && n < 24; i++) {
        gar_item it;
        if (!events_gear(gear[i], &it)) continue;
        if (it.type == 10) { if (has(it.mat_db, it.mat_pkg)) skin = it; continue; }
        items[n++] = it;
    }
    for (unsigned o = 0; o < sizeof order / sizeof *order; o++)
        for (int p = 0; p < n; p++) {
            const gar_item* it = &items[p];
            if (it->type != order[o] || !has(it->model_db, it->model_pkg)) continue;
            const fmt_package* mp = package(it->model_db, it->model_pkg);
            const char* asset = first_model(mp, NULL);
            fmt_model* m = asset ? load_model(mp, asset) : NULL;
            fmt_surfaces s = {0};
            if (!m || !load_surfaces(mp, asset, &s)) { say("rider part %s: %s", it->model_pkg, fmt_error()); if (m) fmt_model_free(m); continue; }
            source src[32];
            int ns = 0;
            if (has(it->mat_db, it->mat_pkg)) src[ns++] = (source){package(it->mat_db, it->mat_pkg), 1};
            src[ns++] = (source){package(skin.mat_db, skin.mat_pkg), 1};
            for (int k = 0; k < n && ns < 31; k++)
                if (k != p && has(items[k].mat_db, items[k].mat_pkg)) src[ns++] = (source){package(items[k].mat_db, items[k].mat_pkg), 0};
            src[ns++] = (source){mp, 0};
            int node_of[256];
            for (int i = 0; i < m->nnodes && i < 256; i++) {
                const int k = fmt_model_find_node(h, m->nodes[i].name);
                node_of[i] = k >= 0 && k < 96 ? k : (i < 96 ? i : 0);
            }
            for (int l = 0, first, count; l < levels_of(m); l++)
            for (int i = (level_range(m, l, &first, &count), first); i < first + count && i < m->nbindings && g_nrider < MAXPIECES; i++) {
                const fmt_model_binding* b = &m->bindings[i];
                if (b->surface >= (uint32_t)s.count) continue;
                const fmt_surface* sf = &s.s[b->surface];
                piece* pc = &g_rider[g_nrider];
                memset(pc, 0, sizeof *pc);
                pc->skinned = sf->skinned && sf->bones;
                if (!pc->skinned) { /* helmet, goggles, neck brace: the vertices are in their node's own space */
                    pc->nbones = 1;
                    pc->node[0] = node_of[b->node];
                    identity(pc->local[0]);
                }
                if (!upload(pc, sf, node_of, (const float (*)[16])inv)) continue;
                if (!l) lowest(pc, sf, (const float (*)[16])g_rider_rest, &g_rider_floor);
                dress(pc, b->material, src, ns);
                g_nrider++;
            }
            fmt_surfaces_free(&s);
            fmt_model_free(m);
        }
    fmt_model_free(h);
}

/* ---- the vehicle: the graphic kit's chassis on its hierarchy, a bike's tyre set, and the part models on their nodes ---- */
static void bike_add(const fmt_surface* sf, const char* binding, int pose_node, const float local[16], const source* src, int nsrc) {
    if (g_nbike >= MAXPIECES) return;
    piece* pc = &g_bike[g_nbike];
    memset(pc, 0, sizeof *pc);
    pc->nbones = 1; /* every surface of the original bikes moves rigidly with one node */
    pc->node[0] = pose_node;
    memcpy(pc->local[0], local, 64);
    if (!upload(pc, sf, NULL, NULL)) return;
    if (!pc->from) lowest(pc, sf, (const float (*)[16])g_bike_rest, &g_bike_floor);
    dress(pc, binding, src, nsrc);
    g_nbike++;
}
/* ---- UTVs, buggies and trucks ----
 * Only the graphic kit names packages: the chassis (model package) and, in the material package, the materials and the four
 * wheel models, each hanging on the hierarchy node its first node names. The damage panels (DMG_) start hidden. Materials as
 * the running game's vehicles have them (OpenReflex ReflexVehicles.cs): the first kit material whose key prefixes the
 * binding's key, else the chassis package's own of that name. */
static void material_key(const char* name, char* out, int size) { /* digits dropped, "__" is "_", cut before the second '_' */
    const int stop = !strncmp(name, "HR_", 3) ? 3 : 2;
    int n = 0, seen = 0;
    for (; *name && n < size - 1; name++) {
        const char c = *name;
        if (c >= '0' && c <= '9') continue;
        if (c == '_' && n > 0 && out[n - 1] == '_') continue;
        if (c == '_' && ++seen == stop) break;
        out[n++] = c;
    }
    out[n] = 0;
}
static void car_dress(piece* pc, const char* binding, const fmt_package* kit, const fmt_package* own) {
    char b[128], k[128];
    material_key(binding, b, sizeof b);
    const fmt_asset* pick = NULL;
    for (int i = 0; kit && !pick && i < kit->nassets; i++) {
        if (strcasecmp(kit->assets[i].type, "material")) continue;
        material_key(kit->assets[i].name, k, sizeof k);
        if (k[0] && !strncasecmp(b, k, strlen(k))) pick = &kit->assets[i];
    }
    const source src[2] = {{kit, 1}, {own, 0}};
    if (!pick) pick = fmt_package_find(own, binding, "material");
    if (pick) dress_asset(pc, pick, src, 2);
    else dress(pc, binding, src, 2);
}
static void car_add(const fmt_model* m, const fmt_surfaces* s, const fmt_model_binding* b, int node, const float local[16], const fmt_package* kit, const fmt_package* own) {
    if (g_nbike >= MAXPIECES || b->surface >= (uint32_t)s->count) return;
    (void)m;
    piece* pc = &g_bike[g_nbike];
    memset(pc, 0, sizeof *pc);
    pc->nbones = 1;
    pc->node[0] = node;
    memcpy(pc->local[0], local, 64);
    if (!upload(pc, &s->s[b->surface], NULL, NULL)) return;
    lowest(pc, &s->s[b->surface], (const float (*)[16])g_bike_rest, &g_bike_floor);
    car_dress(pc, b->material, kit, own);
    g_nbike++;
}
static void car_build(const char* hierarchy, const gar_item* kit) {
    g_from = g_until = 0;
    if (!has(kit->model_db, kit->model_pkg) || !has(kit->mat_db, kit->mat_pkg)) { say("car: no chassis"); return; }
    const fmt_package *body = package(kit->model_db, kit->model_pkg), *paint = package(kit->mat_db, kit->mat_pkg);
    const char* chassis = first_model(body, NULL);
    fmt_model* bm = chassis ? load_model(body, chassis) : NULL;
    fmt_model* hier = load_model(body, hierarchy);
    fmt_surfaces bs = {0};
    if (!bm || !hier || !load_surfaces(body, chassis, &bs)) { say("car: %s", fmt_error()); if (bm) fmt_model_free(bm); if (hier) fmt_model_free(hier); return; }
    g_bike_nodes = hier->nnodes < 96 ? hier->nnodes : 96;
    for (int i = 0; i < g_bike_nodes; i++) {
        const int k = fmt_model_find_node(bm, hier->nodes[i].name);
        memcpy(g_bike_rest[i], k >= 0 ? bm->nodes[k].world : hier->nodes[i].world, 64);
    }
    for (int i = (int)bm->lods[0].first; i < (int)(bm->lods[0].first + bm->lods[0].count); i++) {
        const fmt_model_binding* b = &bm->bindings[i];
        if (!strncasecmp(bm->nodes[b->node].name, "DMG_", 4)) continue;
        const int pose = fmt_model_find_node(hier, bm->nodes[b->node].name);
        float local[16];
        if (bs.s[b->surface].skinned) inverse(bm->nodes[b->node].world, local);
        else identity(local);
        car_add(bm, &bs, b, pose < 0 || pose >= 96 ? 0 : pose, local, paint, body);
    }
    for (int a = 0; a < paint->nassets; a++) {
        const char* asset = paint->assets[a].name;
        if (strcasecmp(paint->assets[a].type, "model") || strcasestr(asset, "Hierarchy")) continue;
        fmt_model* m = load_model(paint, asset);
        fmt_surfaces s = {0};
        if (!m || !m->nnodes || !load_surfaces(paint, asset, &s)) { if (m) fmt_model_free(m); continue; }
        const int attach = fmt_model_find_node(hier, m->nodes[0].name);
        if (attach >= 0 && attach < 96) {
            float root_inv[16];
            inverse(m->nodes[0].world, root_inv);
            const int count = m->nlods ? (int)m->lods[0].count : m->nbindings, first = m->nlods ? (int)m->lods[0].first : 0;
            for (int i = first; i < first + count && i < m->nbindings; i++) {
                const fmt_model_binding* b = &m->bindings[i];
                float local[16];
                mul(m->nodes[b->node].world, root_inv, local);
                car_add(m, &s, b, attach, local, paint, paint);
            }
        } else say("car wheel %s hangs on %s, not a node", asset, m->nodes[0].name);
        fmt_surfaces_free(&s);
        fmt_model_free(m);
    }
    fmt_surfaces_free(&bs);
    fmt_model_free(bm);
    fmt_model_free(hier);
}

static void vehicle_build(int vehicle_model, const int* parts, int nparts) {
    int lv_first = 0, lv_count = 0;
    g_from = g_until = 0;
    const char* hierarchy = events_hierarchy(vehicle_model);
    if (!hierarchy) { say("vehicle model %d: no hierarchy", vehicle_model); return; }
    const int atv = !strncasecmp(hierarchy, "ATV", 3), car = !atv && strncasecmp(hierarchy, "MX", 2);
    say("vehicle model %d: %s", vehicle_model, hierarchy);
    g_is_mx = !atv && !car;
    gar_item items[32], kit = {0}, tyre = {0};
    int n = 0;
    for (int i = 0; i < nparts && n < 32; i++) {
        gar_item it;
        if (!events_part(parts[i], &it)) continue;
        if (it.type == 11) kit = it;
        else items[n++] = it;
        if (it.type == 8 && !atv) tyre = it;
    }
    if (car) { car_build(hierarchy, &kit); return; }
    if (!has(kit.model_db, kit.model_pkg)) { say("vehicle model %d: no chassis", vehicle_model); return; }
    const fmt_package* body = package(kit.model_db, kit.model_pkg);
    const char* chassis = first_model(body, NULL);
    fmt_model* bm = chassis ? load_model(body, chassis) : NULL;
    fmt_model* hier = load_model(body, hierarchy);
    fmt_surfaces bs = {0};
    if (!bm || !hier || !load_surfaces(body, chassis, &bs)) { say("vehicle: %s", fmt_error()); if (bm) fmt_model_free(bm); if (hier) fmt_model_free(hier); return; }
    g_bike_nodes = hier->nnodes < 96 ? hier->nnodes : 96;
    for (int i = 0; i < g_bike_nodes; i++) { /* at rest a node is where the chassis model has it (the parts are placed by that) */
        const int k = fmt_model_find_node(bm, hier->nodes[i].name);
        memcpy(g_bike_rest[i], k >= 0 ? bm->nodes[k].world : hier->nodes[i].world, 64);
    }
    /* the materials the vehicle's parts choose, the kit's first */
    source src[40];
    int ns = 0;
    if (has(kit.mat_db, kit.mat_pkg)) src[ns++] = (source){package(kit.mat_db, kit.mat_pkg), 1};
    for (int i = 0; i < n && ns < 32; i++)
        if (has(items[i].mat_db, items[i].mat_pkg)) src[ns++] = (source){package(items[i].mat_db, items[i].mat_pkg), 1};
    src[ns] = (source){body, 0};
    for (int l = 0; l < levels_of(bm); l++)
    for (int i = (level_range(bm, l, &lv_first, &lv_count), lv_first); i < lv_first + lv_count && i < bm->nbindings; i++) {
        const fmt_model_binding* b = &bm->bindings[i];
        const int pose = fmt_model_find_node(hier, bm->nodes[b->node].name);
        float local[16];
        /* a static surface is in its node's space; a skinned one (the fenders) is stored in model space */
        if (bs.s[b->surface].skinned) inverse(bm->nodes[b->node].world, local);
        else identity(local);
        bike_add(&bs.s[b->surface], b->material, pose < 0 || pose >= 96 ? 0 : pose, local, src, ns + 1);
    }
    static const char* wheel[2][2] = {{"OBJ_FRT_Tire", "OBJ_FRT_Tire"}, {"OBJ_BCK_Tire", "OBJ_BCK_Tire"}};
    for (int w = 0; w < 2 && has(tyre.model_db, tyre.model_pkg); w++) {
        const fmt_package* tp = package(tyre.model_db, tyre.model_pkg);
        const char* asset = first_model(tp, wheel[w][0]);
        fmt_model* tm = asset ? load_model(tp, asset) : NULL;
        fmt_surfaces ts = {0};
        const int pose = fmt_model_find_node(hier, wheel[w][1]);
        if (!tm || pose < 0 || pose >= 96 || !load_surfaces(tp, asset, &ts)) { say("tyre %s: %s", tyre.model_pkg, fmt_error()); if (tm) fmt_model_free(tm); continue; }
        source tsrc[40];
        memcpy(tsrc, src, (size_t)ns * sizeof *src);
        tsrc[ns] = (source){tp, 0};
        for (int l = 0; l < levels_of(tm); l++)
        for (int i = (level_range(tm, l, &lv_first, &lv_count), lv_first); i < lv_first + lv_count && i < tm->nbindings; i++) {
            float local[16];
            identity(local);
            bike_add(&ts.s[tm->bindings[i].surface], tm->bindings[i].material, pose, local, tsrc, ns + 1);
        }
        fmt_surfaces_free(&ts);
        fmt_model_free(tm);
    }
    /* part models (a bike's handlebars, exhaust, hand guards; every part of an ATV): each hangs on the node its first
     * node names; its own root placement is ignored (ReflexBikeModel.cs) */
    for (int k = 0; k < n; k++) {
        const gar_item* it = &items[k];
        if (!has(it->model_db, it->model_pkg) || (!atv && it->type != 7 && it->type != 10 && it->type != 12)) continue;
        const fmt_package* pp = package(it->model_db, it->model_pkg);
        source psrc[40];
        int np = 0;
        if (has(it->mat_db, it->mat_pkg)) psrc[np++] = (source){package(it->mat_db, it->mat_pkg), 1};
        for (int i = 0; i < ns && np < 38; i++) psrc[np++] = (source){src[i].p, 0};
        psrc[np++] = (source){pp, 0};
        for (int a = 0; a < pp->nassets; a++) {
            const char* asset = pp->assets[a].name;
            if (strcasecmp(pp->assets[a].type, "model") || strcasestr(asset, "Hierarchy")) continue;
            fmt_model* m = load_model(pp, asset);
            fmt_surfaces s = {0};
            if (!m || !m->nnodes || !load_surfaces(pp, asset, &s)) { if (m) fmt_model_free(m); continue; }
            const int attach = fmt_model_find_node(hier, m->nodes[0].name), attach_body = fmt_model_find_node(bm, m->nodes[0].name);
            if (attach >= 0 && attach < 96) {
                float root_inv[16];
                inverse(m->nodes[0].world, root_inv);
                for (int l = 0; l < levels_of(m); l++)
                for (int i = (level_range(m, l, &lv_first, &lv_count), lv_first); i < lv_first + lv_count && i < m->nbindings; i++) {
                    const fmt_model_binding* b = &m->bindings[i];
                    if (b->surface >= (uint32_t)s.count || strcasestr(b->material, "Stand")) continue;
                    /* a surface bound to another node than the first (the shock springs) sits on that node of the bike */
                    const int other = b->node != 0 ? fmt_model_find_node(hier, m->nodes[b->node].name) : -1;
                    const int node = other >= 0 && other < 96 && other != attach ? other : attach;
                    float local[16], bind[16];
                    if (s.s[b->surface].skinned) { /* stored in model space: off the node's rest placement */
                        const int k = node == attach ? attach_body : fmt_model_find_node(bm, m->nodes[b->node].name);
                        memcpy(bind, k >= 0 ? bm->nodes[k].world : hier->nodes[node].world, 64);
                        inverse(bind, local);
                    } else if (node != attach) identity(local);
                    else mul(m->nodes[b->node].world, root_inv, local);
                    bike_add(&s.s[b->surface], b->material, node, local, psrc, np);
                }
            } else say("part %s hangs on %s, not a node", asset, m->nodes[0].name);
            fmt_surfaces_free(&s);
            fmt_model_free(m);
        }
    }
    fmt_surfaces_free(&bs);
    fmt_model_free(bm);
    fmt_model_free(hier);
}

int models_open(const char* game_dir) {
    static int state; /* 1 ready, -1 failed */
    if (state) return state > 0;
    state = -1;
    g_in = fmt_install_open(game_dir);
    if (!g_in || !events_load(g_in)) { say("models: %s", fmt_error()); return 0; }
    const char* ext = (const char*)glGetString(GL_EXTENSIONS);
    g_dxt = ext && strstr(ext, "texture_compression_s3tc") != NULL;
    GLint uniforms = 0;
    glGetIntegerv(GL_MAX_VERTEX_UNIFORM_VECTORS, &uniforms);
    /* up to four bones a vertex; a bone is the three columns of a row-vector matrix */
    const char* vs =
        "attribute vec3 p; attribute vec3 n; attribute vec2 t; attribute vec4 b; attribute vec4 w;"
        "uniform mat4 vp; uniform vec4 m[216]; uniform vec4 lamp; varying mediump vec2 uv; varying lowp float lit;"
        "void main() { vec4 v = vec4(p, 1.0); vec4 nv = vec4(n, 0.0); vec3 q = vec3(0.0); vec3 nn = vec3(0.0);"
        "  for (int k = 0; k < 4; k++) { float wk = w[k]; if (wk > 0.0) { int i = int(b[k]) * 3;"
        "    q += wk * vec3(dot(v, m[i]), dot(v, m[i + 1]), dot(v, m[i + 2]));"
        "    nn += wk * vec3(dot(nv, m[i]), dot(nv, m[i + 1]), dot(nv, m[i + 2])); } }"
        "  uv = t; lit = lamp.w + max(dot(normalize(nn), lamp.xyz), 0.0);"
        "  gl_Position = vp * vec4(q, 1.0); }";
    const char* fs =
        "precision mediump float; uniform sampler2D s; uniform float alpha; varying mediump vec2 uv; varying lowp float lit; uniform vec4 tint;"
        "void main() { vec4 c = texture2D(s, uv); if (c.a < alpha) discard; c.rgb = mix(c.rgb, tint.rgb * c.r, tint.a); gl_FragColor = vec4(c.rgb * lit, 1.0); }";
    g_prog = glCreateProgram();
    for (int i = 0; i < 2; i++) {
        GLuint sh = glCreateShader(i ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
        const char* text = i ? fs : vs;
        GLint ok = 0;
        exposure_source(sh, text);
        glCompileShader(sh);
        glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
        if (!ok) { char log[512]; glGetShaderInfoLog(sh, sizeof log, NULL, log); say("model shader %d: %s", i, log); }
        glAttachShader(g_prog, sh);
    }
    static const char* attr[] = {"p", "n", "t", "b", "w"};
    for (int i = 0; i < 5; i++) glBindAttribLocation(g_prog, (GLuint)i, attr[i]);
    glLinkProgram(g_prog);
    exposure_program(g_prog);
    GLint linked = 0;
    glGetProgramiv(g_prog, GL_LINK_STATUS, &linked);
    if (!linked) { say("model program did not link (%d uniform vectors)", uniforms); return 0; }
    g_uvp = glGetUniformLocation(g_prog, "vp");
    g_ub = glGetUniformLocation(g_prog, "m");
    g_ualpha = glGetUniformLocation(g_prog, "alpha");
    g_utint = glGetUniformLocation(g_prog, "tint");
    g_ulamp = glGetUniformLocation(g_prog, "lamp");
    state = 1;
    return 1;
}

static void drop(piece* set, int* n) {
    for (int i = 0; i < *n; i++) { glDeleteBuffers(1, &set[i].vbo); glDeleteBuffers(1, &set[i].ibo); }
    *n = 0;
}
void models_build(int vehicle_model, const int* parts, int nparts, const int* gear, int ngear, int* have_bike, int* have_rider) {
    drop(g_bike, &g_nbike);
    drop(g_rider, &g_nrider);
    if (g_ntex > 300 && !g_stashed) { /* browsing many vehicles: start the textures again */
        for (int i = 0; i < g_ntex; i++) glDeleteTextures(1, &g_tex[i].tex);
        g_ntex = 0;
    }
    g_bike_floor = g_rider_floor = 1e9f;
    g_bike_xmax = g_bike_zmax = -1e9f;
    vehicle_build(vehicle_model, parts, nparts);
    rider_build(gear, ngear);
    g_from = g_until = 0; /* whatever is loaded next has no levels */
    say("models: bike %d pieces, rider %d pieces, %d textures (%s)", g_nbike, g_nrider, g_ntex, g_dxt ? "DXT" : "decoded");
    *have_bike = g_nbike > 0;
    *have_rider = g_nrider > 0;
}

/* ---- the start line's actors (the board holder): a level model skinned by the core's node worlds ---- */
#define NACTORS 134 /* the start girl, crew chiefs, then people.c's kinds */
static piece g_actor[NACTORS][48];
static int g_nactor[NACTORS];
void models_actor_piece(int which, const fmt_model* m, const fmt_surface* sf, int node, unsigned tex, int alpha) {
    if (which >= NACTORS || g_nactor[which] >= 48 || m->nnodes > 96) return;
    static float inv[96][16];
    static int node_of[96];
    for (int i = 0; i < m->nnodes; i++) { node_of[i] = i; inverse(m->nodes[i].world, inv[i]); }
    piece* pc = &g_actor[which][g_nactor[which]];
    memset(pc, 0, sizeof *pc);
    pc->skinned = sf->skinned;
    pc->tex = tex;
    pc->alpha = alpha;
    pc->part = node; /* the node the game hides this part by */
    if (!sf->skinned) { pc->nbones = 1; pc->node[0] = node; identity(pc->local[0]); }
    if (upload(pc, sf, node_of, (const float (*)[16])inv)) g_nactor[which]++;
}

static const uint8_t* g_hidden; /* actor draws: per node, the game's flags (0x10 = hidden) */
static int draw_set(const piece* set, int n, const float (*pose)[16], int npose, float d2) {
    static float u[MAXBONES * 12];
    int tris = 0;
    for (int i = 0; i < n; i++) {
        const piece* pc = &set[i];
        if (g_hidden && pc->part < npose && (g_hidden[pc->part] & 0x10)) continue;
        if (d2 < pc->from * pc->from || (pc->until > 0 && d2 >= pc->until * pc->until)) continue;
        for (int j = 0; j < pc->nbones; j++) {
            float m[16];
            mul(pc->local[j], pose[pc->node[j] < npose ? pc->node[j] : 0], m);
            for (int c = 0; c < 3; c++)
                for (int r = 0; r < 4; r++) u[j * 12 + c * 4 + r] = m[r * 4 + c];
        }
        glUniform4fv(g_ub, pc->nbones * 3, u);
        glUniform1f(g_ualpha, pc->alpha ? 0.5f : -1.0f);
        glUniform4fv(g_utint, 1, pc->tint);
        glUniform4fv(g_ulamp, 1, g_lamp);
        glBindTexture(GL_TEXTURE_2D, pc->tex);
        glBindBuffer(GL_ARRAY_BUFFER, pc->vbo);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, pc->ibo);
        const mvert* at = 0;
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(mvert), at->pos);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(mvert), at->nrm);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(mvert), at->uv);
        glVertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, GL_FALSE, sizeof(mvert), at->bone);
        glVertexAttribPointer(4, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(mvert), at->weight);
        glDrawElements(GL_TRIANGLES, pc->nindex, GL_UNSIGNED_SHORT, 0);
        tris += pc->nindex / 3;
    }
    return tris;
}

/* ---- the computer riders: their own pieces, the shared textures ---- */
#define OTHERS 31 /* a recorded field can fill a 16-slot gate and more (fastai.inc) */
static struct { piece *bike, *rider; int nbike, nrider; } g_other[OTHERS];
void models_stash(int i) {
    if (i < 0 || i >= OTHERS) return;
    drop(g_other[i].bike, &g_other[i].nbike);
    drop(g_other[i].rider, &g_other[i].nrider);
    g_other[i].bike = realloc(g_other[i].bike, (size_t)(g_nbike ? g_nbike : 1) * sizeof(piece));
    g_other[i].rider = realloc(g_other[i].rider, (size_t)(g_nrider ? g_nrider : 1) * sizeof(piece));
    if (!g_other[i].bike || !g_other[i].rider) return;
    memcpy(g_other[i].bike, g_bike, (size_t)g_nbike * sizeof(piece));
    memcpy(g_other[i].rider, g_rider, (size_t)g_nrider * sizeof(piece));
    g_other[i].nbike = g_nbike;
    g_other[i].nrider = g_nrider;
    g_nbike = g_nrider = 0;
    g_stashed = 1;
}
int models_other_draw(const float vp[16], int i, const float* bike, int nbike, const float* rider, int nrider, float d2) {
    if (i < 0 || i >= OTHERS) return 0;
    glUseProgram(g_prog);
    glUniformMatrix4fv(g_uvp, 1, GL_FALSE, vp);
    for (int k = 0; k < 5; k++) glEnableVertexAttribArray((GLuint)k);
    int tris = 0;
    if (nbike > 0) tris += draw_set(g_other[i].bike, g_other[i].nbike, (const float (*)[16])bike, nbike, d2);
    if (nrider > 0) tris += draw_set(g_other[i].rider, g_other[i].nrider, (const float (*)[16])rider, nrider, d2);
    for (int k = 2; k < 5; k++) glDisableVertexAttribArray((GLuint)k);
    return tris;
}

int models_draw(const float vp[16], const float* bike, int nbike, const float* rider, int nrider) {
    glUseProgram(g_prog);
    glUniformMatrix4fv(g_uvp, 1, GL_FALSE, vp);
    for (int i = 0; i < 5; i++) glEnableVertexAttribArray((GLuint)i);
    int tris = 0;
    if (nbike > 0) tris += draw_set(g_bike, g_nbike, (const float (*)[16])bike, nbike, 0);
    if (nrider > 0) tris += draw_set(g_rider, g_nrider, (const float (*)[16])rider, nrider, 0);
    for (int i = 2; i < 5; i++) glDisableVertexAttribArray((GLuint)i);
    return tris;
}

int models_actor_draw(const float vp[16], int which, const float* pose, int nnodes, const uint8_t* flags) {
    if (which >= NACTORS || !g_nactor[which] || nnodes <= 0) return 0;
    glUseProgram(g_prog);
    glUniformMatrix4fv(g_uvp, 1, GL_FALSE, vp);
    for (int i = 0; i < 5; i++) glEnableVertexAttribArray((GLuint)i);
    g_hidden = flags;
    const int tris = draw_set(g_actor[which], g_nactor[which], (const float (*)[16])pose, nnodes, 0);
    g_hidden = NULL;
    for (int i = 2; i < 5; i++) glDisableVertexAttribArray((GLuint)i);
    return tris;
}

/* ---- Vehicle Select's rider: the garage's standing idle, sampled as ReflexRiderAnim.cs does ---- */
static struct {
    fmt_buf file;
    int tried, ntracks, root, fps, trans_rate, frames, row_base, stride;
    float length;
    const uint8_t* data;
    int track[96]; /* of each hierarchy node; -1 none */
} g_idle;

static int le32(const uint8_t* p) { int v; memcpy(&v, p, 4); return v; }

static int idle_load(void) {
    if (g_idle.tried) return g_idle.data != NULL;
    g_idle.tried = 1;
    if (fmt_install_read_named(g_in, "RiderUIAnimations", "Base", "SC_RU_HC_Anim_NoLoop_01", "anim", &g_idle.file)) { say("garage idle: %s", fmt_error()); return 0; }
    const uint8_t* b = g_idle.file.data;
    const size_t size = g_idle.file.size;
    if (size < 80 || le32(b) != -11 || le32(b + 4) != 0x12345678) return 0;
    const int data_size = le32(b + 8);
    g_idle.ntracks = le32(b + 12);
    if (g_idle.ntracks <= 0 || g_idle.ntracks > 128) return 0;
    size_t p = 16;
    const char* names[128];
    for (int i = 0; i < g_idle.ntracks; i++) {
        if (p + 4 > size) return 0;
        const int n = le32(b + p);
        p += 4;
        if (n <= 0 || n >= 256 || p + (size_t)n > size) return 0;
        names[i] = (const char*)b + p;
        p += (size_t)n;
    }
    if (p + 64 + (size_t)data_size != size) return 0;
    const uint8_t* k = b + p;
    g_idle.root = le32(k + 4);
    g_idle.fps = le32(k + 8);
    g_idle.trans_rate = le32(k + 12);
    memcpy(&g_idle.length, k + 16, 4);
    g_idle.row_base = le32(k + 28);
    g_idle.frames = le32(k + 32);
    g_idle.stride = (g_idle.ntracks + 1) & ~1;
    if (le32(k + 36) != g_idle.ntracks || le32(k + 40) != g_idle.ntracks || g_idle.frames <= 0 || g_idle.length <= 0 || g_idle.row_base <= 0 ||
        le32(k + 44) != 16 * (g_idle.row_base + g_idle.ntracks) || le32(k + 44) + 8 * g_idle.stride * g_idle.frames != data_size) return 0;
    for (int i = 0; i < 96; i++) {
        g_idle.track[i] = -1;
        for (int t = 0; i < g_rider_nodes && t < g_idle.ntracks; t++)
            if (!strcmp(names[t], g_rider_name[i])) { g_idle.track[i] = t; break; }
    }
    g_idle.data = k + 64;
    return 1;
}

/* the bones' world matrices at time t, hung on root */
static void idle_pose(float t, const float root[16], float out[][16]) {
    t = fmodf(t, g_idle.length);
    const float f = (float)g_idle.fps * t;
    int frame = (int)f;
    if (frame > g_idle.frames - 1) frame = g_idle.frames - 1;
    const int next = frame + 1 >= g_idle.frames ? frame : frame + 1;
    const float frac = next == frame ? 0 : f - (float)frame;
    const uint8_t* rot = g_idle.data + 16 * (g_idle.row_base + g_idle.ntracks);
    for (int i = 0; i < g_rider_nodes; i++) {
        float local[16];
        identity(local);
        const int tr = g_idle.track[i];
        if (tr >= 0) {
            float a[4], c[4], q[4], d = 0, v[3];
            for (int j = 0; j < 4; j++) {
                int16_t x, y;
                memcpy(&x, rot + 8 * (g_idle.stride * frame + tr) + 2 * j, 2);
                memcpy(&y, rot + 8 * (g_idle.stride * next + tr) + 2 * j, 2);
                a[j] = x * 3.0518509e-05f;
                c[j] = y * 3.0518509e-05f;
                d += a[j] * c[j];
            }
            float len = 0; /* frames are 1/30 s apart: a normalised blend matches the slerp to well under a pixel */
            for (int j = 0; j < 4; j++) { q[j] = a[j] + ((d < 0 ? -c[j] : c[j]) - a[j]) * frac; len += q[j] * q[j]; }
            len = len > 1e-8f ? 1 / sqrtf(len) : 0;
            const float qx = q[0] * len, qy = q[1] * len, qz = q[2] * len, qw = q[3] * len;
            const float x2 = qx * 2, y2 = qy * 2, z2 = qz * 2, xx = qx * x2, yy = qy * y2, zz = qz * z2, xy = qy * x2, xz = qz * x2, yz = qz * y2, wx = qw * x2, wy = qw * y2, wz = qw * z2;
            local[0] = 1 - (zz + yy); local[1] = xy + wz; local[2] = xz - wy;
            local[4] = xy - wz; local[5] = 1 - (zz + xx); local[6] = yz + wx;
            local[8] = xz + wy; local[9] = yz - wx; local[10] = 1 - (yy + xx);
            memcpy(v, g_idle.data + 16 * (g_idle.row_base + tr), 12);
            if (tr == g_idle.root) {
                const float at = (float)g_idle.trans_rate * t;
                int r0 = (int)at;
                if (r0 > g_idle.row_base - 1) r0 = g_idle.row_base - 1;
                const int r1 = r0 + 1 >= g_idle.row_base ? r0 : r0 + 1;
                const float g = r1 == r0 ? 0 : at - (float)r0;
                float m0[3], m1[3];
                memcpy(m0, g_idle.data + 16 * r0, 12);
                memcpy(m1, g_idle.data + 16 * r1, 12);
                for (int j = 0; j < 3; j++) v[j] = m0[j] * (1 - g) + m1[j] * g;
            }
            memcpy(local + 12, v, 12);
        }
        const int pr = g_rider_parent[i];
        mul(local, pr < 0 ? root : out[pr], out[i]);
    }
}

/* Vehicle Select's picture: the vehicle on the floor in its rest pose; the rider idling at its front right, turned
 * 35 degrees to the viewer (OpenReflex's placement; its gaps of 0.8 and 0.6 ft) */
void models_preview(const float vp[16], int place, const float from[3]) {
    /* the menus light their models from the camera's side, brighter than a track does (fitted to the original's screens) */
    const float len = sqrtf(from[0] * from[0] + from[1] * from[1] + from[2] * from[2]);
    for (int i = 0; i < 3; i++) g_lamp[i] = from[i] / len * 0.65f;
    g_lamp[3] = 0.8f;
    static float bike[96][16], rider[96][16];
    static double began;
    /* a dirt bike stands turned 31 degrees and off centre, the rider close at its right: fitted to the original's screen
     * (original-capture/reference/orig_ridersel.png). The other vehicles stand square: not yet compared */
    static const float tc = 0.8535f, ts_ = 0.5210f;
    float turn[16] = {tc, 0, -ts_, 0, 0, 1, 0, 0, ts_, 0, tc, 0, 1.12f, 0, -0.97f, 1};
    for (int i = 0; i < g_bike_nodes; i++) {
        memcpy(bike[i], g_bike_rest[i], 64);
        bike[i][13] -= g_bike_floor;
        if (g_is_mx && place != 3) mul(bike[i], turn, bike[i]);
    }
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    const double now = ts.tv_sec + ts.tv_nsec * 1e-9;
    if (!began) began = now;
    if (g_nrider && idle_load()) {
        const float c = cosf(-35 * 3.14159265f / 180), n = sinf(-35 * 3.14159265f / 180);
        float root[16] = {c, 0, -n, 0, 0, 1, 0, 0, n, 0, c, 0, 0, 0, 0, 1};
        idle_pose(0, root, rider);
        /* how far his body reaches about where he stands, and how far his soles are under his lowest joint */
        float xmin = 1e9f, zmin = 1e9f, low = 1e9f, rest_low = 1e9f;
        for (int i = 0; i < g_rider_nodes; i++) {
            if (g_idle.track[i] < 0) continue;
            if (rider[i][12] < xmin) xmin = rider[i][12];
            if (rider[i][14] < zmin) zmin = rider[i][14];
            if (rider[i][13] < low) low = rider[i][13];
            if (g_rider_rest[i][13] < rest_low) rest_low = g_rider_rest[i][13];
        }
        const float flesh = 0.25f; /* the skin beyond the joints */
        if (place == 2) {
            root[12] = 0;
            root[14] = 0;
        } else if (g_bike_nodes && g_nbike) {
            root[12] = g_bike_xmax + 0.8f - (xmin - flesh);
            root[14] = g_bike_zmax + 0.6f - (zmin - flesh);
        } else {
            root[12] = 3.3f;
            root[14] = 2.4f;
        }
        if (g_is_mx && place != 2) { /* his feet where the original has them */
            float fx = 0, fz = 0;
            int nf = 0;
            for (int i = 0; i < g_rider_nodes; i++)
                if (g_idle.track[i] >= 0 && rider[i][13] < low + 0.6f) fx += rider[i][12], fz += rider[i][14], nf++;
            if (nf) root[12] = -1.89f - fx / nf, root[14] = 0.98f - fz / nf;
        }
        root[13] = -(low - (rest_low - g_rider_floor));
        idle_pose((float)(now - began), root, rider);
    } else
        for (int i = 0; i < g_rider_nodes; i++) {
            memcpy(rider[i], g_rider_rest[i], 64);
            rider[i][12] += 3.3f; rider[i][13] -= g_rider_floor; rider[i][14] += 2.4f;
        }
    models_draw(vp, &bike[0][0], g_nbike && place != 2 ? g_bike_nodes : 0, &rider[0][0], g_nrider && place != 3 ? g_rider_nodes : 0);
    memcpy(g_lamp, RACE_LAMP, sizeof g_lamp);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
}

fmt_install* models_install(void) { return g_in; }
unsigned models_texture(const void* asset) {
    const unsigned id = texture(asset);
    if (id) {
        const fmt_asset* a = asset;
        say("texture %s uploaded", a->name);
    }
    return id;
}
/* a team's texture from the graphic kits, by the package and name the game put on a crew chief's shirt; 0: not found */
unsigned models_kit_texture(const char* pkg, const char* name) {
    static const char* const db[] = {"MX_GraphicKits", "ATV_GraphicKits", "MXDLC01_graphickit", "ATVDLC01_graphickit"};
    for (unsigned i = 0; i < sizeof db / sizeof *db; i++) {
        const fmt_package* p = package(db[i], pkg);
        const fmt_asset* a = p ? fmt_package_find(p, name, "texture") : NULL;
        if (a) return texture(a);
    }
    say("kit texture %s / %s not found", pkg, name);
    return 0;
}
void models_dress(const void* material, unsigned* tex, int* alpha) {
    piece pc;
    memset(&pc, 0, sizeof pc);
    dress_asset(&pc, material, NULL, 0);
    *tex = pc.tex;
    *alpha = pc.alpha;
}
