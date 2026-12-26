/* The level's scenery and barriers: the entities the front end places as static models (ReflexScenery.cs StaticTypes) from
 * the Base subscene. GLES2 here has no instancing, so what never moves is merged per texture and 160 ft cell, with the
 * ground's lighting baked into the vertices; physics props (tyres, bales) are drawn one by one at the core's live matrices.
 * Each model's own draw distance and its lowest level of detail are used. Not ported: ambient-occlusion (second UV) maps,
 * per-shader lighting, animated entities (crowd, staff, flags) and particles. */
#define _GNU_SOURCE
#include <GLES2/gl2.h>
#include <android/log.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "exposure.h"
#include "forest.h"
#include "waves.h"
#include <time.h>
#include "rx_api.h"
#include "fmt_bxml.h"
#include "fmt_model.h"
#include "fmt_scene.h"
#include "ground.h"
#include "models.h"
#include "rx_podium_api.h"
#include "screens.h"
#include "scenery.h"
#include "settings.h"

#define say(...) __android_log_print(ANDROID_LOG_INFO, "rxview", __VA_ARGS__)
#define CELL 160.0f
#define SMALL_RADIUS 6.0f /* feet: tyres, bales, posts and the like */
#define FAR_DISTANCE 1500.0f /* for a model that names no draw distance */

typedef struct { float p[3], uv[2]; uint8_t c[4]; float uv1[2]; } svert;
typedef struct { svert* v; uint16_t* i; int nv, ni, cv, ci; GLuint vbo, ibo; } mesh;
/* alpha: 0 opaque, 1 alpha tested, 2 Alpine's end of the world (pre-lit landscape under a grain), 3 the same, blended.
 *        4 an arena's light beam, see-through
 * light: how a vertex is coloured: 3 none, its normal is carried instead (beams); 0 by the sun and sky, 1 by its own colours only (pre-lit), 2 the same at half (the
 * program doubles) */
/* alpha 5: a picture times its baked light map (on the other coordinates). light 4: an even colour, scale (no lighting) */
typedef struct { GLuint tex; int alpha; GLuint grain; int light; GLuint mask; float scale, bright; int add; float cp[3]; } look;
/* static geometry of one texture in one cell, [0] full detail, [1] lowest */
typedef struct { look l; int cx, cz, reach, small; mesh m[2]; float lo[3], hi[3], lod_at; } batch;
typedef struct { look l; mesh m[2]; } part;
typedef struct {
    char name[96];
    fmt_model* m;
    fmt_surfaces s;
    float draw, lod_at, radius;
    part* parts; int nparts; /* built when a prop first uses the model */
} kind;
typedef struct { int kind, entity; float m[16]; int shown; part* parts; int nparts; int gate; float rest[16]; } prop;

static batch* g_batch;
static int g_nbatch, g_cbatch;
static kind g_kind[1024];
static int g_nkind;
static prop* g_prop;
static int g_nprop;
static fmt_level* g_lv;
static int g_where[1024], g_nwhere = -1; /* live props to placed ones */

static void append(mesh* m, const svert* v, int nv, const uint32_t* tri, int ntri) {
    if (m->nv + nv > m->cv) { m->cv = (m->nv + nv) * 2; m->v = realloc(m->v, (size_t)m->cv * sizeof *m->v); }
    if (m->ni + ntri * 3 > m->ci) { m->ci = (m->ni + ntri * 3) * 2; m->i = realloc(m->i, (size_t)m->ci * sizeof *m->i); }
    memcpy(m->v + m->nv, v, (size_t)nv * sizeof *v);
    for (int k = 0; k < ntri * 3; k++) m->i[m->ni + k] = (uint16_t)(m->nv + tri[k]);
    m->nv += nv;
    m->ni += ntri * 3;
}
static void upload(mesh* m) {
    if (!m->ni) return;
    glGenBuffers(1, &m->vbo);
    glBindBuffer(GL_ARRAY_BUFFER, m->vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)m->nv * sizeof *m->v, m->v, GL_STATIC_DRAW);
    glGenBuffers(1, &m->ibo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m->ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)m->ni * 2, m->i, GL_STATIC_DRAW);
    free(m->v);
    free(m->i);
    m->v = NULL;
    m->i = NULL;
}

/* a point or (w 0) a direction through a row-vector matrix */
static void apply(const float m[16], const float in[3], float w, float out[3]) {
    for (int k = 0; k < 3; k++) out[k] = in[0] * m[k] + in[1] * m[4 + k] + in[2] * m[8 + k] + w * m[12 + k];
}

static int kind_of(const char* name) {
    for (int k = 0; k < g_nkind; k++)
        if (!strcmp(g_kind[k].name, name)) return g_kind[k].m ? k : -1;
    if (g_nkind == 1024) return -1;
    kind* d = &g_kind[g_nkind++];
    snprintf(d->name, sizeof d->name, "%s", name);
    fmt_buf b = {0}, c = {0};
    if (fmt_level_read_asset(g_lv, name, "model", &b) || fmt_level_read_asset(g_lv, name, "surface", &c) ||
        fmt_surfaces_parse(c.data, c.size, FMT_SURF_FALLBACK_UP, &d->s)) {
        say("scenery %s: %s", name, fmt_error());
    } else if ((d->m = fmt_model_parse(b.data, b.size)) != NULL) {
        uint32_t dist = 0;
        if (b.size >= 172) memcpy(&dist, b.data + 168, 4);
        d->draw = dist ? (float)dist : FAR_DISTANCE;
        d->lod_at = d->m->nlods > 1 ? (float)d->m->lods[1].distance : 1e9f;
        for (int i = 0; i < d->s.count; i++)
            for (int v = 0; v < d->s.s[i].nverts; v++) {
                const float* p = d->s.s[i].pos + 3 * v;
                const float r = sqrtf(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
                if (r > d->radius) d->radius = r;
            }
    }
    fmt_buf_free(&b);
    fmt_buf_free(&c);
    return d->m ? g_nkind - 1 : -1;
}

/* the binding's material name: the entity's MaterialList slot when it names one the level has */
/* the entity's own material for a slot, else the model's */
static const char* material_of(const fmt_entity* e, int slot, const char* binding) {
    const int list = fmt_entity_field(e, "MaterialList");
    if (list >= 0) {
        const int item = fmt_bxml_child(e->doc, list, slot);
        const int ref = item >= 0 ? fmt_bxml_child(e->doc, item, 0) : -1;
        const char* over = ref >= 0 ? fmt_bxml_attr_str(e->doc, ref, "name") : NULL;
        if (over && over[0] && fmt_level_find_asset(g_lv, over, "material")) return over;
    }
    return binding;
}
static GLuint flat_texture(int level) {
    static GLuint id[2];
    GLuint* t = &id[level != 0];
    if (!*t) {
        const uint8_t px[4] = {(uint8_t)level, (uint8_t)level, (uint8_t)level, 255};
        glGenTextures(1, t);
        glBindTexture(GL_TEXTURE_2D, *t);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    }
    return *t;
}

static look look_of(const fmt_entity* e, int slot, const char* binding) {
    static struct { char name[96]; look l; } known[600];
    static int n;
    const char* name = material_of(e, slot, binding);
    for (int i = 0; i < n; i++)
        if (!strcmp(known[i].name, name)) return known[i].l;
    look l = {0, 0, 0, 0, 0, 1, 0, 0, {0, 0, 0}};
    char shader[96] = "";
    const fmt_asset* a = fmt_level_find_asset(g_lv, name, "material");
    if (a) models_dress(a, &l.tex, &l.alpha);
    /* ReflexSceneryMaterial.cs's modes for these three: texture 0 is the grain, texture 1 the landscape */
    if (a && (!strcmp(name, "FR_AL_EoW_Base_PreLit") || !strcmp(name, "FR_AL_EoW_Base_PreLit_Alpha"))) {
        l.grain = models_material_texture(a, 0);
        l.tex = models_material_texture(a, 1);
        l.alpha = name[strlen(name) - 1] == 'a' ? 3 : 2;
        l.light = 1;
    } else if (a && !strcmp(name, "FR_AL_EoW_RivBirchLrg")) {
        l.alpha = 1;
        l.light = 2;
    }
    if (a) models_material_shader(a, shader, sizeof shader);
    /* the light beams and the dust across the warehouse doors: dust, a gradient over the view angle, the beam's shape */
    if (strstr(shader, "LightBeam") || !strcmp(shader, "SX_DLC_FY_Light_Grad")) {
        l.tex = models_material_texture(a, 0);
        l.grain = models_material_texture(a, 1);
        l.mask = models_material_texture(a, 2);
        l.alpha = 4;
        l.light = 3;
    }
    /* Cheyenne's glacier and far mountains blend detail layers; their own colour map is what is drawn of them here */
    if (!strncmp(shader, "FR_CH_Glacier", 13) || !strcmp(shader, "FR_CH_EoW_NoTemp")) {
        const GLuint own = models_material_texture(a, shader[6] == 'G' ? 2 : 1);
        if (own) l.tex = own;
    }
    /* the vertex-blended rock cliffs (VXB): the same */
    if (strstr(shader, "_VXB_")) l.scale = 3;
    /* on Cheyenne's blended rock and ice the vertex colour is the mixing weights, not a tint: scale 3 leaves it out */
    if (!strncmp(shader, "FR_CH_", 6) && strstr(shader, "NoTemp")) l.scale = 3;
    /* Renne's far mountains (ReflexOriginalScenery.shader, ModeRenneMountains): the dirt at twice the coordinates, squared */
    if (!strcmp(shader, "NAT_RE_B_Mountains")) {
        l.tex = models_material_texture(a, 0);
        l.alpha = 10;
    }
    /* Renne's outer ground (ModeRenneEdge): texture 0 is not a colour but a control map (green: how much light dirt over the
     * track dirt, and with blue how bright), textures 1 and 2 the two dirts at 64 x. Its normal map is not used */
    if (!strcmp(shader, "NAT_RE_A_EOW") || !strcmp(shader, "NAT_RE_B_EOW")) {
        const GLuint control = models_material_texture(a, 0), light = models_material_texture(a, 1), track = models_material_texture(a, 2);
        if (control && light && track) l.tex = light, l.grain = track, l.mask = control, l.alpha = 11, l.light = 0;
    }
    /* Gibson's cliffs: the decal overlaid with the detail at two sizes (ReflexOriginalScenery.shader, ModeGibsonCliff) */
    if (!strncmp(shader, "FR_GI_CliffRock", 15)) {
        const GLuint detail = models_material_texture(a, 0), decal = models_material_texture(a, 1);
        if (detail && decal) {
            l.tex = detail;
            l.grain = decal;
            l.alpha = 9;
        }
    }
    /* the glow programs (ReflexLightGlow.shader): light rays, glows and see-through cards; and the light bulbs */
    const int rays = !strcmp(shader, "godraytest") || !strcmp(shader, "FF_Lightrays");
    const int plane = !strcmp(shader, "FR_CH_VistaFogPlane1") || !strcmp(shader, "FF_DoorFog") || !strcmp(shader, "NAT_DA_GodRay_NoTemp") || !strcmp(shader, "NAT_BE_FogPlane");
    const int card = !strcmp(shader, "HDRSafeTransFog") || !strcmp(shader, "HDRSafeTransparency");
    if (rays || plane) {
        l.grain = rays ? models_material_texture(a, 0) : flat_texture(0);
        l.tex = rays ? models_material_texture(a, 1) : flat_texture(255);
        l.alpha = 6;
        l.light = 5;
    } else if (card || !strcmp(shader, "Template_LightGlow")) {
        l.tex = models_material_texture(a, 0);
        l.alpha = 7;
        l.light = 5;
        l.scale = card; /* a card's alpha is the texture's own */
    } else if (!strcmp(shader, "Template_Prelit_Color_Dim_Ctl")) {
        float c[4] = {1.0f, 0.952941f, 0.109804f, 1.0f};
        models_material_vector(a, "usr_constant_color", c);
        const float power = models_material_value(a, "usr_prelit_power", 1);
        for (int k = 0; k < 3; k++) l.cp[k] = c[k] * power;
        l.tex = models_material_texture(a, 0);
        l.bright = models_material_value(a, "usr_dim_amount", 1);
        l.alpha = 8;
        l.light = 5;
    }
    /* the practice lot's floodlight bloom: a card see-through by its own alpha (Template_Prelit_Map_A: two-sided, blended) */
    if (!strcmp(name, "UI_COM_Light_Bloom")) {
        l.tex = models_material_texture(a, 0);
        l.alpha = 7;
        l.light = 5;
        l.scale = 1;
        l.cp[0] = 1; /* the program adds usr_power = 1 to the colour: white */
    }
    /* the lamp discs themselves are Template_Prelit_Map_Ctl at power 5.58: their picture saturates to white */
    if (!strcmp(name, "UI_COM_Light_Glow")) {
        l.tex = flat_texture(255);
        l.light = 4;
        l.scale = 2;
        shader[0] = 0; /* keep these: the prelit rule below would take the material's power */
    }
    /* blowing snow, smoke and falling water (ReflexOriginalScenery.shader, alpha source 9): see-through by the texture's alpha
     * times the vertex's. Held still, and unlit where the game lights them by the sun */
    if (!strcmp(shader, "Template_Animated_UV_nonlit_alpha")) {
        l.tex = models_material_texture(a, 0);
        l.alpha = 7;
        l.light = 5;
        l.scale = 2; /* the vertex's alpha, not its red */
    }
    if ((l.alpha >= 6 && l.alpha <= 8) || l.alpha == 4) l.add = models_material_additive(a);
    /* the pre-lit programs, as ReflexSceneryMaterial.cs and ReflexOriginalScenery.shader have them */
    if (!strcmp(shader, "Template_Prelit_VXC") || !strcmp(shader, "Template_Prelit_VXC_Alpha_TR"))
        l.light = 2;
    else if (strstr(shader, "Template_Prelit_Background"))
        l.light = 4;
    else if (!strcmp(shader, "Template_Prelit_Map_Ctl")) {
        l.light = 4;
        l.scale = models_material_value(a, "usr_prelit_power", 1);
    } else if (!strcmp(shader, "Template_Prelit") || !strcmp(shader, "Template_Prelit_Stadiums") || !strcmp(shader, "Template_Prelit_VertexColor") || !strcmp(shader, "Template_Sx_sp_hills")) {
        const GLuint picture = models_material_texture(a, 1), map = models_material_texture(a, 0);
        if (picture && map) {
            l.tex = picture;
            l.grain = map;
            l.alpha = 5;
            l.light = !strcmp(shader, "Template_Prelit_VertexColor") ? 2 : 4;
            /* the picture on the first coordinates and its light map on the second, whatever the sampler is called */
            if (!strcmp(shader, "Template_Prelit_Stadiums")) l.bright = models_material_value(a, "usr_brightness", 0);
        }
    }
    if (!a) say("scenery: no material %s", name);
    if (n < 600) { snprintf(known[n].name, 96, "%s", name); known[n++].l = l; }
    return l;
}

/* one binding's vertices placed by node and (when given) entity matrix, lit where they end up */
static svert* place(const fmt_surface* s, const float node[16], const float* entity, const float light_frame[16], const look* l) {
    const int prelit = l->light;
    const float scale = l->scale;
    svert* v = malloc((size_t)s->nverts * sizeof *v);
    for (int i = 0; i < s->nverts; i++) {
        float p[3], n[3], q[3], wn[3];
        apply(node, s->pos + 3 * i, 1, p);
        apply(node, s->nrm + 3 * i, 0, n);
        if (entity) { apply(entity, p, 1, q); memcpy(p, q, sizeof p); }
        apply(light_frame, n, 0, wn);
        memcpy(v[i].p, p, sizeof p);
        memcpy(v[i].uv, s->uv0 + 2 * i, 8);
        memcpy(v[i].uv1, s->uv1 + 2 * i, 8);
        if (prelit == 5) {
            /* a glow keeps its own vertex colour; the normal goes (folded onto two numbers) where the light map would */
            for (int k = 0; k < 4; k++) v[i].c[k] = s->color ? s->color[4 * i + k] : 255;
            if (l->alpha == 7 && l->scale > 0) v[i].c[0] = l->scale > 1 ? v[i].c[3] : 255;
            if (l->alpha == 7) v[i].c[1] = l->cp[0] > 0 ? 255 : 0; /* drawn white, only its shape from the texture */
            if (l->alpha == 8) {
                v[i].c[3] = v[i].c[0];
                for (int k = 0; k < 3; k++) v[i].c[k] = (uint8_t)(l->cp[k] > 1 ? 255 : l->cp[k] < 0 ? 0 : 255 * l->cp[k]);
            }
            const float sum = fabsf(wn[0]) + fabsf(wn[1]) + fabsf(wn[2]);
            float x = sum > 0 ? wn[0] / sum : 0, z = sum > 0 ? wn[2] / sum : 0;
            if (wn[1] < 0) {
                const float fx = (1 - fabsf(z)) * (x >= 0 ? 1 : -1), fz = (1 - fabsf(x)) * (z >= 0 ? 1 : -1);
                x = fx;
                z = fz;
            }
            v[i].uv1[0] = x;
            v[i].uv1[1] = z;
            continue;
        }
        if (prelit == 4) {
            const float q = 127.5f * scale;
            v[i].c[0] = v[i].c[1] = v[i].c[2] = (uint8_t)(q > 255 ? 255 : q < 0 ? 0 : q);
            v[i].c[3] = 255;
            continue;
        }
        if (prelit == 3) {
            const float len = sqrtf(wn[0] * wn[0] + wn[1] * wn[1] + wn[2] * wn[2]);
            for (int k = 0; k < 3; k++) v[i].c[k] = (uint8_t)(128 + 127 * (len > 0 ? wn[k] / len : 0));
            v[i].c[3] = 255;
            continue;
        }
        if (prelit) {
            for (int k = 0; k < 4; k++) v[i].c[k] = (uint8_t)((s->color ? s->color[4 * i + k] : 255) / (k < 3 ? prelit : 1));
            continue;
        }
        ground_light(wn, v[i].c);
        if (s->color && scale != 3)
            for (int k = 0; k < 3; k++) v[i].c[k] = (uint8_t)(v[i].c[k] * s->color[4 * i + k] / 255);
    }
    return v;
}

static batch* batch_for(look l, float x, float z, int reach, int small, int lod, int nverts) {
    const int cx = (int)floorf(x / CELL), cz = (int)floorf(z / CELL);
    for (int i = g_nbatch - 1; i >= 0; i--) {
        batch* b = &g_batch[i];
        if (b->l.tex == l.tex && b->l.alpha == l.alpha && b->l.grain == l.grain && b->l.light == l.light && b->l.scale == l.scale && b->l.bright == l.bright && b->l.mask == l.mask && b->l.add == l.add && !memcmp(b->l.cp, l.cp, sizeof l.cp) && b->cx == cx && b->cz == cz && b->reach == reach && b->small == small && b->m[lod].nv + nverts <= 65535) return b;
    }
    if (g_nbatch == g_cbatch) { g_cbatch = g_cbatch ? g_cbatch * 2 : 256; g_batch = realloc(g_batch, (size_t)g_cbatch * sizeof *g_batch); }
    batch* b = &g_batch[g_nbatch++];
    memset(b, 0, sizeof *b);
    b->l = l;
    b->cx = cx;
    b->cz = cz;
    b->reach = reach;
    b->small = small;
    b->lod_at = 1e9f;
    b->lo[0] = b->lo[1] = b->lo[2] = 1e30f;
    b->hi[0] = b->hi[1] = b->hi[2] = -1e30f;
    return b;
}

static void place_static(const fmt_entity* e, kind* d, const float m[16]) {
    static const float identity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    const int rigged = e->type && !strcmp(e->type, "AnimEntitySingleAnimLoopRSData"); /* flags, markers: their rest shape */
    const int reach = (int)(d->draw / 250.0f + 0.999f); /* models of like draw distance share batches */
    for (int lod = 0; lod < 2; lod++) {
        const fmt_model_lod* L = &d->m->lods[lod ? d->m->nlods - 1 : 0];
        for (unsigned j = 0; j < L->count; j++) {
            const fmt_model_binding* bd = &d->m->bindings[L->first + j];
            const fmt_surface* s = &d->s.s[bd->surface];
            if (s->nverts <= 0 || s->nverts > 65535 || (s->skinned && !rigged)) continue;
            batch* b = batch_for(look_of(e, (int)j, bd->material), m[12], m[14], reach, d->radius < SMALL_RADIUS, lod, s->nverts);
            svert* v = place(s, s->skinned ? identity : d->m->nodes[bd->node].world, m, m, &b->l);
            for (int i = 0; i < s->nverts; i++)
                for (int k = 0; k < 3; k++) {
                    if (v[i].p[k] < b->lo[k]) b->lo[k] = v[i].p[k];
                    if (v[i].p[k] > b->hi[k]) b->hi[k] = v[i].p[k];
                }
            if (d->lod_at < b->lod_at) b->lod_at = d->lod_at;
            append(&b->m[lod], v, s->nverts, s->tris, s->ntris);
            free(v);
        }
    }
}

static void place_prop(const fmt_entity* e, int k, const float m[16]) {
    kind* d = &g_kind[k];
    prop* p = &g_prop[g_nprop++];
    p->kind = k;
    p->entity = (int)e->id;
    p->shown = 1;
    memcpy(p->m, m, 64);
    memcpy(p->rest, m, 64);
    p->gate = !strcmp(e->type, "DropGateRSData");
    /* props of one model and one set of materials share their buffers */
    for (int i = 0; i < g_nprop - 1; i++)
        if (g_prop[i].kind == k && g_prop[i].nparts && g_prop[i].parts[0].l.tex == look_of(e, 0, d->m->bindings[d->m->lods[0].first].material).tex) {
            p->parts = g_prop[i].parts;
            p->nparts = g_prop[i].nparts;
            return;
        }
    p->nparts = (int)d->m->lods[0].count;
    p->parts = calloc((size_t)p->nparts, sizeof *p->parts);
    for (int lod = 0; lod < 2; lod++) {
        const fmt_model_lod* L = &d->m->lods[lod ? d->m->nlods - 1 : 0];
        for (unsigned j = 0; j < L->count && (int)j < p->nparts; j++) {
            const fmt_model_binding* bd = &d->m->bindings[L->first + j];
            const fmt_surface* s = &d->s.s[bd->surface];
            if (s->nverts <= 0 || s->nverts > 65535 || s->skinned) continue;
            if (!lod) p->parts[j].l = look_of(e, (int)j, bd->material);
            svert* v = place(s, d->m->nodes[bd->node].world, NULL, m, &p->parts[j].l);
            append(&p->parts[j].m[lod], v, s->nverts, s->tris, s->ntris);
            free(v);
        }
    }
    for (int j = 0; j < p->nparts; j++) { upload(&p->parts[j].m[0]); upload(&p->parts[j].m[1]); }
}

/* ---- drawing ---- */
static struct { GLuint p; GLint vp, world, eye, sun, fog, fc0, fc1, bright; } g_pr[12]; /* by look.alpha */
static void program_build(int alpha) {
    static const char* vs =
        "attribute vec3 p; attribute vec4 c; attribute vec2 t; uniform mat4 vp; uniform mat4 world; uniform vec3 eye;"
        "uniform vec3 sun; uniform vec4 fog; uniform vec3 fc0; uniform vec3 fc1;"
        "varying mediump vec2 uv; varying mediump vec2 guv; varying lowp vec3 lit; varying lowp float va; varying lowp vec4 haze;"
        "attribute vec2 u; varying mediump vec2 uv1;"
        "void main() { vec4 w = world * vec4(p, 1.0); gl_Position = vp * w; uv = t; uv1 = u; guv = t * 256.0; lit = c.rgb; va = c.a;"
        "  vec3 d = eye - w.xyz; float dist = length(d); d /= max(dist, 0.001);"
        "  float f = clamp((dist - fog.x) / max(fog.y - fog.x, 1.0), 0.0, 1.0);"
        "  vec3 s = normalize(vec3(sun.x, (d.y + sun.y) * 0.5, sun.z));"
        "  float k = clamp(dot(s, d) * 0.5 + 0.5, 0.0, 1.0); k = clamp(k + k, 0.0, 1.0);"
        "  haze = vec4(mix(fc0, fc1, k), clamp(f * (fog.w - fog.z) + fog.z, 0.0, 1.0)); }";
    /* ps_fr_al_eow as ReflexOriginalScenery.shader has it: t = .25 + .5 grain; rgb = 2 (p + c q) */
#define EOW(a) "precision mediump float; uniform sampler2D s; uniform sampler2D g; varying mediump vec2 uv; varying mediump vec2 guv;" \
    "varying lowp vec3 lit; varying lowp float va; varying lowp vec4 haze;" \
    "void main() { vec3 c = texture2D(s, uv).rgb; float t = 0.25 + 0.5 * texture2D(g, guv).r;" \
    "  vec3 p = c * t; vec3 col = 2.0 * (p + c * (c + t - 2.0 * p - 0.5));" \
    "  gl_FragColor = vec4(mix(col, haze.rgb, haze.a), " a "); }"
    /* SX_KI_LightBeam: the dust, brightened and fogged; alpha (1 - gradient(1 - |V.N|)) x the beam's shape */
    static const char* beam_vs =
        "attribute vec3 p; attribute vec4 c; attribute vec2 t; uniform mat4 vp; uniform mat4 world; uniform vec3 eye;"
        "uniform vec3 sun; uniform vec4 fog; uniform vec3 fc0; uniform vec3 fc1;"
        "varying mediump vec2 uv; varying lowp float g; varying lowp vec4 haze;"
        "void main() { vec4 w = world * vec4(p, 1.0); gl_Position = vp * w; uv = t;"
        "  vec3 d = eye - w.xyz; float dist = length(d); d /= max(dist, 0.001);"
        "  g = 1.0 - abs(dot(d, normalize(mat3(world[0].xyz, world[1].xyz, world[2].xyz) * (c.xyz * 2.0 - 1.0))));"
        "  float f = clamp((dist - fog.x) / max(fog.y - fog.x, 1.0), 0.0, 1.0);"
        "  haze = vec4(fc0, clamp(f * (fog.w - fog.z) + fog.z, 0.0, 1.0)); }";
    static const char* glow_vs =
        "attribute vec3 p; attribute vec4 c; attribute vec2 t; attribute vec2 u; uniform mat4 vp; uniform mat4 world; uniform vec3 eye;"
        "uniform vec3 sun; uniform vec4 fog; uniform vec3 fc0; uniform vec3 fc1;"
        "varying mediump vec2 uv; varying lowp float g; varying lowp vec4 vc; varying lowp vec4 haze;"
        "void main() { vec4 w = world * vec4(p, 1.0); gl_Position = vp * w; uv = t; vc = c;"
        "  vec3 n = vec3(u.x, 1.0 - abs(u.x) - abs(u.y), u.y);"
        "  if (n.y < 0.0) n.xz = (1.0 - abs(n.zx)) * vec2(n.x >= 0.0 ? 1.0 : -1.0, n.z >= 0.0 ? 1.0 : -1.0);"
        "  vec3 d = eye - w.xyz; float dist = length(d); d /= max(dist, 0.001);"
        "  g = 1.0 - abs(dot(d, normalize(mat3(world[0].xyz, world[1].xyz, world[2].xyz) * n)));"
        "  float f = clamp((dist - fog.x) / max(fog.y - fog.x, 1.0), 0.0, 1.0);"
        "  haze = vec4(fc0, clamp(f * (fog.w - fog.z) + fog.z, 0.0, 1.0)); }";
#define GLOW "precision mediump float; uniform sampler2D s; uniform sampler2D g2; uniform float bright; varying mediump vec2 uv;" \
    "varying lowp float g; varying lowp vec4 vc; varying lowp vec4 haze; void main() {"
    static const char* fs[12] = {
        "precision mediump float; uniform sampler2D s; varying mediump vec2 uv; varying lowp vec3 lit; varying lowp vec4 haze;"
        "void main() { gl_FragColor = vec4(mix(texture2D(s, uv).rgb * lit * 2.0, haze.rgb, haze.a), 1.0); }",
        "precision mediump float; uniform sampler2D s; varying mediump vec2 uv; varying lowp vec3 lit; varying lowp vec4 haze;"
        "void main() { vec4 c = texture2D(s, uv); if (c.a < 0.5) discard; gl_FragColor = vec4(mix(c.rgb * lit * 2.0, haze.rgb, haze.a), 1.0); }",
        EOW("1.0"),
        EOW("va"),
        "precision mediump float; uniform sampler2D s; uniform sampler2D g2; uniform sampler2D m; varying mediump vec2 uv;"
        "varying lowp float g; varying lowp vec4 haze;"
        "void main() { float a = clamp((1.0 - texture2D(g2, vec2(g, 1.0 - g)).r) * texture2D(m, uv).r, 0.0, 1.0);"
        "  gl_FragColor = vec4(texture2D(s, uv).rgb * haze.a * 5.0 + haze.rgb, a); }",
        "precision mediump float; uniform sampler2D s; uniform sampler2D g; uniform float bright; varying mediump vec2 uv; varying mediump vec2 uv1;"
        "varying lowp vec3 lit; varying lowp vec4 haze;"
        "void main() { vec3 m = texture2D(g, uv1).rgb; vec3 col = texture2D(s, uv).rgb * m * lit * 2.0 + m.r * bright;"
        "  gl_FragColor = vec4(mix(col, haze.rgb, haze.a), 1.0); }",
        GLOW "  float a = (1.0 - texture2D(g2, vec2(g, 1.0 - g)).r) * texture2D(s, uv).r * vc.a;"
        "  gl_FragColor = vec4(mix(vc.rgb, haze.rgb, haze.a), a); }",
        GLOW "  vec4 x = texture2D(s, uv); gl_FragColor = vec4(mix(mix(x.rgb, vec3(1.0), vc.g), haze.rgb, haze.a), x.a * vc.r); }",
        GLOW "  vec3 k = texture2D(s, vec2(g, 1.0 - g)).rgb; gl_FragColor = vec4(mix(k * (bright - vc.rgb) + vc.rgb, haze.rgb, haze.a), vc.a); }",
        "precision mediump float; uniform sampler2D s; uniform sampler2D g; varying mediump vec2 uv; varying lowp vec3 lit; varying lowp vec4 haze;"
        "vec3 over(vec3 a, vec3 b) { vec3 p = a * b; return clamp(2.0 * (p + a * (a + b - 2.0 * p - 0.5)), 0.0, 1.0); }"
        "void main() { vec3 d = over(over(texture2D(g, uv * vec2(0.1, 0.2)).rgb, texture2D(s, uv * 3.0).rgb), texture2D(s, uv * 6.0).rgb);"
        "  gl_FragColor = vec4(mix(d * lit * 2.0, haze.rgb, haze.a), 1.0); }",
        "precision mediump float; uniform sampler2D s; varying mediump vec2 uv; varying lowp vec4 haze;"
        "void main() { vec3 c = texture2D(s, uv * 2.0).rgb; gl_FragColor = vec4(mix(c * c * 2.0, haze.rgb, haze.a), 1.0); }",
        "precision mediump float; uniform sampler2D s; uniform sampler2D g; uniform sampler2D m; varying mediump vec2 uv; varying lowp vec3 lit; varying lowp vec4 haze;"
        "void main() { vec3 o = texture2D(m, uv).rgb; vec3 d = mix(texture2D(g, uv * 64.0).rgb, texture2D(s, uv * 64.0).rgb, o.g);"
        "  gl_FragColor = vec4(mix(d * (o.g * o.b * 0.75) * lit * 2.0, haze.rgb, haze.a), 1.0); }"};
    const char* text[2] = {alpha >= 6 && alpha <= 8 ? glow_vs : alpha == 4 ? beam_vs : vs, fs[alpha]};
    GLuint p = glCreateProgram();
    for (int i = 0; i < 2; i++) {
        GLuint s = glCreateShader(i ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
        GLint ok = 0;
        exposure_source(s, text[i]);
        glCompileShader(s);
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) say("scenery shader %d failed", i);
        glAttachShader(p, s);
    }
    glBindAttribLocation(p, 0, "p");
    glBindAttribLocation(p, 1, "c");
    glBindAttribLocation(p, 2, "t");
    glBindAttribLocation(p, 3, "u");
    glLinkProgram(p);
    exposure_program(p);
    g_pr[alpha].p = p;
    g_pr[alpha].bright = glGetUniformLocation(p, "bright");
    g_pr[alpha].vp = glGetUniformLocation(p, "vp");
    g_pr[alpha].world = glGetUniformLocation(p, "world");
    g_pr[alpha].eye = glGetUniformLocation(p, "eye");
    g_pr[alpha].sun = glGetUniformLocation(p, "sun");
    g_pr[alpha].fog = glGetUniformLocation(p, "fog");
    g_pr[alpha].fc0 = glGetUniformLocation(p, "fc0");
    g_pr[alpha].fc1 = glGetUniformLocation(p, "fc1");
    glUseProgram(p);
    glUniform1i(glGetUniformLocation(p, alpha == 4 || (alpha >= 6 && alpha <= 8) ? "g2" : "g"), 1);
    glUniform1i(glGetUniformLocation(p, "m"), 2);
}

static int outside(const float m[16], const float lo[3], const float hi[3]);
/* The stands' crowd (ReflexCrowdBillboard.shader, the port of the level's own "crowd" program): a model holds one quad a seat,
 * its corners all at the seat; the program spreads them to face the camera (1.75 x 3.75 ft half sizes) and picks the one of
 * 16 views from the seat's facing. Not ported: the animated rows, shirt tints and empty seats. */
typedef struct { float p[3], n[3], uv[2]; uint8_t c[4]; } cvert;
typedef struct { GLuint tex, vbo, ibo; int ni; float lo[3], hi[3]; } seats;
static seats* g_seats;
static int g_nseats, g_cseats;
static struct { GLuint prog; GLint vp, right, up, fwd; } g_crowd;
static void crowd_place(const fmt_entity* e, const kind* d, const float m[16]) {
    const fmt_model_lod* L = &d->m->lods[0];
    for (unsigned j = 0; j < L->count; j++) {
        const fmt_model_binding* bd = &d->m->bindings[L->first + j];
        const fmt_surface* s = &d->s.s[bd->surface];
        if (s->nverts <= 0 || s->nverts > 65535) continue;
        const look l = look_of(e, (int)j, bd->material);
        if (!l.tex) continue;
        cvert* v = malloc((size_t)s->nverts * sizeof *v);
        uint16_t* idx = malloc((size_t)s->ntris * 6);
        if (g_nseats == g_cseats) { g_cseats = g_cseats ? g_cseats * 2 : 128; g_seats = realloc(g_seats, (size_t)g_cseats * sizeof *g_seats); }
        seats* b = &g_seats[g_nseats++];
        for (int k = 0; k < 3; k++) { b->lo[k] = 1e30f; b->hi[k] = -1e30f; }
        for (int i = 0; i < s->nverts; i++) {
            float q[3], n[3];
            apply(d->m->nodes[bd->node].world, s->pos + 3 * i, 1, q);
            apply(m, q, 1, v[i].p);
            apply(d->m->nodes[bd->node].world, s->nrm + 3 * i, 0, n);
            apply(m, n, 0, v[i].n);
            memcpy(v[i].uv, s->uv0 + 2 * i, 8);
            for (int k = 0; k < 4; k++) v[i].c[k] = s->color ? s->color[4 * i + k] : 255;
            for (int k = 0; k < 3; k++) {
                if (v[i].p[k] - 4 < b->lo[k]) b->lo[k] = v[i].p[k] - 4;
                if (v[i].p[k] + 4 > b->hi[k]) b->hi[k] = v[i].p[k] + 4;
            }
        }
        for (int i = 0; i < s->ntris * 3; i++) idx[i] = (uint16_t)s->tris[i];
        b->tex = l.tex;
        b->ni = s->ntris * 3;
        glGenBuffers(1, &b->vbo);
        glBindBuffer(GL_ARRAY_BUFFER, b->vbo);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)s->nverts * sizeof *v, v, GL_STATIC_DRAW);
        glGenBuffers(1, &b->ibo);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, b->ibo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, b->ni * 2, idx, GL_STATIC_DRAW);
        free(v);
        free(idx);
    }
}
static GLuint small_program(const char* vs, const char* fs, const char* const* attr, int nattr) {
    const char* text[2] = {vs, fs};
    GLuint p = glCreateProgram();
    for (int i = 0; i < 2; i++) {
        GLuint s = glCreateShader(i ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
        GLint ok = 0;
        exposure_source(s, text[i]);
        glCompileShader(s);
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) say("scenery program failed");
        glAttachShader(p, s);
    }
    for (int i = 0; i < nattr; i++) glBindAttribLocation(p, (GLuint)i, attr[i]);
    glLinkProgram(p);
    exposure_program(p);
    return p;
}
static int crowd_draw(const float vp[16], const float eye[3]) {
    if (!g_nseats) return 0;
    if (!g_crowd.prog) {
        static const char* attr[] = {"p", "c", "t", "n"};
        g_crowd.prog = small_program(
            "attribute vec3 p; attribute vec4 c; attribute vec2 t; attribute vec3 n; uniform mat4 vp; uniform vec3 right; uniform vec3 up; uniform vec3 fwd;"
            "varying mediump vec2 uv; varying lowp vec3 lit;"
            "void main() { vec2 corner = (t * vec2(2.0, -2.0) + vec2(-1.0, 1.0)) * vec2(1.75, 3.75);"
            "  float side = step(0.0, dot(n, right)); float k = clamp(dot(-n, fwd) * 0.5, 0.0, 1.0);"
            "  float a = mix(k, max(0.875 - k, 0.0), side);"
            "  uv = vec2((t.x + floor(a * 16.0)) / 16.0, t.y); lit = c.rgb;"
            "  gl_Position = vp * vec4(p + right * corner.x + up * corner.y, 1.0); }",
            "precision mediump float; uniform sampler2D s; varying mediump vec2 uv; varying lowp vec3 lit;"
            "void main() { vec4 c = texture2D(s, uv); if (c.a < 0.395) discard; gl_FragColor = vec4(c.rgb * lit, 1.0); }", attr, 4);
        g_crowd.vp = glGetUniformLocation(g_crowd.prog, "vp");
        g_crowd.right = glGetUniformLocation(g_crowd.prog, "right");
        g_crowd.up = glGetUniformLocation(g_crowd.prog, "up");
        g_crowd.fwd = glGetUniformLocation(g_crowd.prog, "fwd");
    }
    glUseProgram(g_crowd.prog);
    glUniformMatrix4fv(g_crowd.vp, 1, GL_FALSE, vp);
    /* the camera's axes are the matrix's columns */
    const GLint at_u[3] = {g_crowd.right, g_crowd.up, g_crowd.fwd};
    const int column[3] = {0, 1, 3};
    for (int a = 0; a < 3; a++) {
        const int c = column[a];
        const float x = vp[c], y = vp[4 + c], z = vp[8 + c], len = sqrtf(x * x + y * y + z * z);
        const float axis[3] = {x / len, y / len, z / len};
        glUniform3fv(at_u[a], 1, axis);
    }
    glEnableVertexAttribArray(3);
    int tris = 0;
    for (int i = 0; i < g_nseats; i++) {
        const seats* b = &g_seats[i];
        const float dx = fmaxf(fmaxf(b->lo[0] - eye[0], eye[0] - b->hi[0]), 0), dz = fmaxf(fmaxf(b->lo[2] - eye[2], eye[2] - b->hi[2]), 0);
        if (dx * dx + dz * dz > FAR_DISTANCE * FAR_DISTANCE || outside(vp, b->lo, b->hi)) continue;
        glBindTexture(GL_TEXTURE_2D, b->tex);
        glBindBuffer(GL_ARRAY_BUFFER, b->vbo);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, b->ibo);
        const cvert* v = 0;
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(cvert), v->p);
        glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(cvert), v->c);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(cvert), v->uv);
        glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, sizeof(cvert), v->n);
        glDrawElements(GL_TRIANGLES, b->ni, GL_UNSIGNED_SHORT, 0);
        tris += b->ni / 3;
    }
    glDisableVertexAttribArray(3);
    return tris;
}

/* The sun (ReflexLightGlow.cs): a camera-facing card, sized by its entity's matrix, blended by its texture's alpha times
 * its second texture's, unfogged (program SUN_Material). */
static struct { GLuint prog, vbo, ibo, tex, cover; GLint vp, right, up, fwd, at; int ni; float pos[3]; } g_sun;
static void sun_load(const fmt_entity* e, const char* model, const float place[16]) {
    const int k = kind_of(model);
    if (k < 0 || !g_kind[k].m->nlods || !fmt_entity_bool(e, "StartEnabled", 1)) return;
    const kind* d = &g_kind[k];
    const fmt_model_lod* L = &d->m->lods[0];
    float scale[3];
    for (int a = 0; a < 3; a++) scale[a] = sqrtf(place[4 * a] * place[4 * a] + place[4 * a + 1] * place[4 * a + 1] + place[4 * a + 2] * place[4 * a + 2]);
    mesh m = {0};
    for (unsigned j = 0; j < L->count; j++) {
        const fmt_model_binding* bd = &d->m->bindings[L->first + j];
        const fmt_surface* s = &d->s.s[bd->surface];
        if (s->nverts <= 0 || m.nv + s->nverts > 65535) continue;
        if (!g_sun.tex) {
            const fmt_asset* a = fmt_level_find_asset(g_lv, material_of(e, (int)j, bd->material), "material");
            if (a) { g_sun.tex = models_material_texture(a, 0); g_sun.cover = models_material_texture(a, 1); }
        }
        svert* v = malloc((size_t)s->nverts * sizeof *v);
        for (int i = 0; i < s->nverts; i++) {
            apply(d->m->nodes[bd->node].world, s->pos + 3 * i, 1, v[i].p);
            for (int a = 0; a < 3; a++) v[i].p[a] *= scale[a];
            memcpy(v[i].uv, s->uv0 + 2 * i, 8);
            for (int a = 0; a < 4; a++) v[i].c[a] = s->color ? s->color[4 * i + a] : 255;
        }
        append(&m, v, s->nverts, s->tris, s->ntris);
        free(v);
    }
    if (!m.ni || !g_sun.tex || !g_sun.cover) { say("sun %s: nothing to draw", model); return; }
    g_sun.ni = m.ni;
    memcpy(g_sun.pos, place + 12, 12);
    upload(&m);
    g_sun.vbo = m.vbo;
    g_sun.ibo = m.ibo;
    static const char* attr[] = {"p", "c", "t"};
    g_sun.prog = small_program(
        "attribute vec3 p; attribute vec4 c; attribute vec2 t; uniform mat4 vp; uniform vec3 right; uniform vec3 up; uniform vec3 fwd; uniform vec3 at; varying mediump vec2 uv;"
        "void main() { uv = t; vec4 q = vp * vec4(at + right * p.x + up * p.y + fwd * p.z, 1.0); q.z = min(q.z, q.w * 0.9999); gl_Position = q; }",
        "precision mediump float; uniform sampler2D s; uniform sampler2D a; varying mediump vec2 uv;"
        "void main() { gl_FragColor = vec4(texture2D(s, uv).rgb, texture2D(a, uv).a); }", attr, 3);
    g_sun.vp = glGetUniformLocation(g_sun.prog, "vp");
    g_sun.right = glGetUniformLocation(g_sun.prog, "right");
    g_sun.up = glGetUniformLocation(g_sun.prog, "up");
    g_sun.fwd = glGetUniformLocation(g_sun.prog, "fwd");
    g_sun.at = glGetUniformLocation(g_sun.prog, "at");
    glUseProgram(g_sun.prog);
    glUniform1i(glGetUniformLocation(g_sun.prog, "a"), 1);
    say("sun: %d triangles at %.0f %.0f %.0f, scale %.0f", g_sun.ni / 3, g_sun.pos[0], g_sun.pos[1], g_sun.pos[2], scale[0]);
}
static void sun_draw(const float vp[16]) {
    if (!g_sun.ni) return;
    glUseProgram(g_sun.prog);
    glUniformMatrix4fv(g_sun.vp, 1, GL_FALSE, vp);
    const GLint at_u[3] = {g_sun.right, g_sun.up, g_sun.fwd};
    const int column[3] = {0, 1, 3};
    for (int a = 0; a < 3; a++) {
        const int c = column[a];
        const float x = vp[c], y = vp[4 + c], z = vp[8 + c], len = sqrtf(x * x + y * y + z * z);
        const float axis[3] = {x / len, y / len, z / len};
        glUniform3fv(at_u[a], 1, axis);
    }
    glUniform3fv(g_sun.at, 1, g_sun.pos);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glBindBuffer(GL_ARRAY_BUFFER, g_sun.vbo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g_sun.ibo);
    const svert* v = 0;
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(svert), v->p);
    glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(svert), v->c);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(svert), v->uv);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, g_sun.cover);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, g_sun.tex);
    glDrawElements(GL_TRIANGLES, g_sun.ni, GL_UNSIGNED_SHORT, 0);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

/* the sky: the level's dome drawn round the camera at the far end of the depth range, after everything solid so that only
 * what is still open costs anything */
static struct { GLuint prog, vbo, ibo, tex; GLint vp, eye, gain_at; int ni; float gain; int night; GLuint blend, base; float colour[4], star[4], r1[4], r2[4]; int comp; float sat_scale[3], sat_bias[3], lum[2]; } g_sky;
static void sky_load(const fmt_entity* e, const char* model) {
    const int k = kind_of(model);
    if (k < 0 || !g_kind[k].m->nlods) return;
    const kind* d = &g_kind[k];
    const fmt_model_lod* L = &d->m->lods[0];
    mesh m = {0};
    float place[16];
    if (fmt_entity_matrix(e, place)) return;
    for (unsigned j = 0; j < L->count; j++) {
        const fmt_model_binding* bd = &d->m->bindings[L->first + j];
        const fmt_surface* s = &d->s.s[bd->surface];
        if (s->nverts <= 0 || m.nv + s->nverts > 65535) continue;
        if (!g_sky.tex) {
            g_sky.tex = look_of(e, (int)j, bd->material).tex;
            const fmt_asset* a = fmt_level_find_asset(g_lv, material_of(e, (int)j, bd->material), "material");
            /* colour = texture * (w - 1); the DLC levels' other sky program is not ported and draws as it is */
            g_sky.gain = a ? models_material_value(a, "usr_self_bracketing_value", 2.0f) - 1.0f : 1.0f;
            char shader[96] = "";
            if (a) models_material_shader(a, shader, sizeof shader);
            if (!strcmp(shader, "SkyEntityComp") && models_sky_program(a, g_sky.sat_scale, g_sky.sat_bias, g_sky.lum)) {
                g_sky.base = models_material_texture(a, 1);
                g_sky.comp = g_sky.base != 0;
                if (g_sky.comp) g_sky.tex = models_material_texture(a, 0);
                say("sky program: lum %.3f %.3f, scale %.3f %.3f %.3f, bias %.3f %.3f %.3f", g_sky.lum[0], g_sky.lum[1], g_sky.sat_scale[0],
                    g_sky.sat_scale[1], g_sky.sat_scale[2], g_sky.sat_bias[0], g_sky.sat_bias[1], g_sky.sat_bias[2]);
            }
            if (!strcmp(shader, "Template_Luma_Sky_Nighttime")) {
                /* ReflexOriginalSkyNight.shader: the star mask, the blend picture, the sky picture */
                g_sky.night = 1;
                g_sky.blend = models_material_texture(a, 1);
                g_sky.base = models_material_texture(a, 2);
                for (int k = 0; k < 4; k++) g_sky.star[k] = 1;
                g_sky.r1[0] = 4, g_sky.r2[1] = 3;
                models_material_vector(a, "usr_blend_color", g_sky.colour);
                models_material_vector(a, "usr_star_color", g_sky.star);
                models_material_vector(a, "usr_star_mask_transform_r1", g_sky.r1);
                models_material_vector(a, "usr_star_mask_transform_r2", g_sky.r2);
            }
        }
        svert* v = malloc((size_t)s->nverts * sizeof *v);
        for (int i = 0; i < s->nverts; i++) {
            float q[3];
            apply(d->m->nodes[bd->node].world, s->pos + 3 * i, 0, q);
            apply(place, q, 0, v[i].p); /* the dome follows the camera: neither its own nor its entity's offset counts */
            memcpy(v[i].uv, s->uv0 + 2 * i, 8);
            memset(v[i].c, 128, 4);
        }
        append(&m, v, s->nverts, s->tris, s->ntris);
        free(v);
    }
    if (!m.ni || !g_sky.tex) { say("sky %s: nothing to draw", model); return; }
    g_sky.ni = m.ni;
    upload(&m);
    g_sky.vbo = m.vbo;
    g_sky.ibo = m.ibo;
    static const char* vs = "attribute vec3 p; attribute vec2 t; uniform mat4 vp; uniform vec3 eye; varying mediump vec2 uv;"
                            "void main() { uv = t; gl_Position = (vp * vec4(p + eye, 1.0)).xyww; }";
    static const char* fs = "precision mediump float; uniform sampler2D s; uniform float gain; varying mediump vec2 uv; void main() { gl_FragColor = vec4(texture2D(s, uv).rgb * gain, 1.0); }";
    static const char* night = "precision mediump float; uniform sampler2D s; uniform sampler2D b; uniform sampler2D k; uniform float gain;"
        "uniform vec3 colour; uniform vec3 star; uniform vec2 r1; uniform vec2 r2; varying mediump vec2 uv;"
        "void main() { vec3 w = texture2D(b, uv).rgb; vec3 base = mix(texture2D(k, uv).rgb * gain, colour, w);"
        "  vec3 m = texture2D(s, uv.x * r1 + uv.y * r2).rgb * w; gl_FragColor = vec4(mix(base, star, m), 1.0); }";
    static const char* comp = "precision mediump float; uniform sampler2D s; uniform sampler2D k; uniform vec2 lum; uniform vec3 sc; uniform vec3 bi;"
        "varying mediump vec2 uv; void main() { gl_FragColor = vec4((texture2D(s, uv).r * lum.x + lum.y) * (texture2D(k, uv).rgb * sc + bi), 1.0); }";
    const char* text[2] = {vs, g_sky.night ? night : g_sky.comp ? comp : fs};
    g_sky.prog = glCreateProgram();
    for (int i = 0; i < 2; i++) {
        GLuint s = glCreateShader(i ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
        exposure_source(s, text[i]);
        glCompileShader(s);
        glAttachShader(g_sky.prog, s);
    }
    glBindAttribLocation(g_sky.prog, 0, "p");
    glBindAttribLocation(g_sky.prog, 2, "t");
    glLinkProgram(g_sky.prog);
    exposure_program(g_sky.prog);
    g_sky.vp = glGetUniformLocation(g_sky.prog, "vp");
    g_sky.eye = glGetUniformLocation(g_sky.prog, "eye");
    g_sky.gain_at = glGetUniformLocation(g_sky.prog, "gain");
    if (g_sky.comp) {
        glUseProgram(g_sky.prog);
        glUniform1i(glGetUniformLocation(g_sky.prog, "k"), 2);
        glUniform2fv(glGetUniformLocation(g_sky.prog, "lum"), 1, g_sky.lum);
        glUniform3fv(glGetUniformLocation(g_sky.prog, "sc"), 1, g_sky.sat_scale);
        glUniform3fv(glGetUniformLocation(g_sky.prog, "bi"), 1, g_sky.sat_bias);
    }
    if (g_sky.night) {
        glUseProgram(g_sky.prog);
        glUniform1i(glGetUniformLocation(g_sky.prog, "b"), 1);
        glUniform1i(glGetUniformLocation(g_sky.prog, "k"), 2);
        glUniform3fv(glGetUniformLocation(g_sky.prog, "colour"), 1, g_sky.colour);
        glUniform3fv(glGetUniformLocation(g_sky.prog, "star"), 1, g_sky.star);
        glUniform2fv(glGetUniformLocation(g_sky.prog, "r1"), 1, g_sky.r1);
        glUniform2fv(glGetUniformLocation(g_sky.prog, "r2"), 1, g_sky.r2);
    }
    say("sky: %s, %d triangles", model, g_sky.ni / 3);
}
static void sky_draw(const float vp[16], const float eye[3]) {
    if (!g_sky.ni) return;
    glUseProgram(g_sky.prog);
    glUniformMatrix4fv(g_sky.vp, 1, GL_FALSE, vp);
    glUniform3fv(g_sky.eye, 1, eye);
    glUniform1f(g_sky.gain_at, g_sky.gain);
    glDepthFunc(GL_LEQUAL);
    glDisableVertexAttribArray(1);
    glBindBuffer(GL_ARRAY_BUFFER, g_sky.vbo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g_sky.ibo);
    const svert* at = 0;
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(svert), at->p);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(svert), at->uv);
    if (g_sky.night || g_sky.comp) {
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, g_sky.blend);
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, g_sky.base);
        glActiveTexture(GL_TEXTURE0);
    }
    glBindTexture(GL_TEXTURE_2D, g_sky.tex);
    glDrawElements(GL_TRIANGLES, g_sky.ni, GL_UNSIGNED_SHORT, 0);
    glEnableVertexAttribArray(1);
    glDepthFunc(GL_LESS);
}

/* ---- still water ----
 * WaterSystemRSData: the asset has the surface's matrix, size and a description map (green: where there is water; blue: the
 * blend between the material's two colour sets). Colour as the game's lake program (ReflexWater.shader, ps_lake_lod1) with a
 * flat surface: the water colour, mixed towards the level's reflection cube at grazing angles, rippled by the game's wave map
 * (waves.c) which a river scrolls along its flow map (ps_river_lod1). Refraction is off in the PC original, so it has no depth
 * tint: the base is the water colour by its amount. Not ported: wakes, the moving of the surface itself by the waves. A lake's
 * wave weights are simplified (the original blends them by clipmap level). */
#define NWATER 4
static struct {
    GLuint vbo, ibo, desc; int ni;
    float colour[2][4], refl[2][4];
    float flow_rate, wave_scale;
    int river;
} g_water[NWATER];
static int g_nwater;
static struct { GLuint prog, cube, waves; GLint vp, eye, sun, fog, fc0, fc1, c, r, scroll, w; } g_wp;

static float half_float(unsigned h) {
    const int e = (h >> 10) & 31, m = h & 1023;
    const float v = e == 0 ? ldexpf((float)m, -24) : ldexpf((float)(m + 1024), e - 25);
    return h & 0x8000 ? -v : v;
}
/* the cube's six faces; stored as a quarter of the value, since the original's is brighter than 1 */
static void water_cube(const char* name) {
    fmt_buf b = {0};
    const fmt_asset* a = name ? fmt_level_find_asset(g_lv, name, "texture") : NULL;
    if (!a || !models_asset_read(a, &b) || b.size < 56 || *(const uint32_t*)b.data != 0x77ddcc00u) {
        say("water: no reflection map %s", name ? name : "");
        fmt_buf_free(&b);
        return;
    }
    const int32_t* h = (const int32_t*)b.data;
    const int count = h[4], levels = h[10], size = h[11], format = h[13];
    if (levels <= 0 || count != 6 * levels || (format != 113 && format != 21 && format != 22)) {
        say("water: reflection map %s: format %d not read", name, format);
        fmt_buf_free(&b);
        return;
    }
    glGenTextures(1, &g_wp.cube);
    glBindTexture(GL_TEXTURE_CUBE_MAP, g_wp.cube);
    const int bpp = format == 113 ? 8 : 4;
    size_t at = 56 + 8 * (size_t)count;
    uint8_t* px = malloc((size_t)size * size * 4);
    for (int f = 0; f < 6; f++)
        for (int l = 0; l < levels; l++) {
            uint32_t bytes;
            memcpy(&bytes, (const uint8_t*)b.data + 56 + 8 * (f * levels + l), 4);
            if (l == 0 && at + (size_t)size * size * bpp <= b.size) {
                const uint8_t* s = (const uint8_t*)b.data + at;
                for (int i = 0; i < size * size; i++) {
                    for (int k = 0; k < 3; k++) {
                        float v;
                        if (format == 113) {
                            uint16_t u;
                            memcpy(&u, s + 8 * i + 2 * k, 2);
                            v = half_float(u);
                        } else
                            v = s[4 * i + 2 - k] / 255.0f;
                        px[4 * i + k] = (uint8_t)(v <= 0 ? 0 : v >= 4 ? 255 : v * 63.75f);
                    }
                    px[4 * i + 3] = 255;
                }
                glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + f, 0, GL_RGBA, size, size, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
            }
            at += bytes;
        }
    free(px);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    fmt_buf_free(&b);
}

static void water_load(const fmt_entity* e) {
    const char* wn = fmt_entity_asset(e, "WaterAsset");
    const char* mn = fmt_entity_asset(e, "MaterialAsset");
    const fmt_asset* wa = wn ? fmt_level_find_asset(g_lv, wn, "water") : NULL;
    const fmt_asset* ma = mn ? fmt_level_find_asset(g_lv, mn, "material") : NULL;
    fmt_buf b = {0};
    if (g_nwater >= NWATER || !wa || !ma || !models_asset_read(wa, &b) || b.size < 0xe0 || *(const uint32_t*)b.data != 0x77770360u) {
        say("water: %s / %s not read", wn ? wn : "?", mn ? mn : "?");
        fmt_buf_free(&b);
        return;
    }
    const uint8_t* d = (const uint8_t*)b.data;
    float m[16], sx, sz;
    int32_t flag[3], w = 0, h = 0;
    memcpy(m, d + 0x8c, 64);
    memcpy(&sx, d + 0xcc, 4);
    memcpy(&sz, d + 0xd0, 4);
    memcpy(flag, d + 0xd4, 12);
    size_t p = 0xe0;
    int32_t fw = 0, fh = 0;
    const uint8_t* flow = NULL; /* a river's flow map: two half floats a texel, the wave map's place there */
    if (flag[0] && p + 8 <= b.size) {
        memcpy(&fw, d + p, 4);
        memcpy(&fh, d + p + 4, 4);
        if (fw > 0 && fh > 0 && p + 8 + (size_t)fw * fh * 4 <= b.size) flow = d + p + 8;
        p += 8 + (size_t)fw * fh * 4;
    }
    uint8_t* px = NULL;
    float hscale = 0, hoff = 0;
    uint16_t* heights = NULL; /* a river's surface, per texel: (R << 8 | A) / 65535 * scale + offset (ReflexWater.shader) */
    if (flag[1] && p + 8 <= b.size) {
        memcpy(&w, d + p, 4);
        memcpy(&h, d + p + 4, 4);
        if (flag[2] && p + 16 <= b.size) memcpy(&hscale, d + p + 8, 4), memcpy(&hoff, d + p + 12, 4);
        p += flag[2] ? 16 : 8;
        if (w > 0 && h > 0 && p + (size_t)w * h * 4 <= b.size) {
            px = malloc((size_t)w * h * 4);
            for (size_t i = 0; i < (size_t)w * h; i++) {
                const uint8_t* s = d + p + 4 * i;
                px[4 * i] = 0;
                px[4 * i + 1] = s[1];
                px[4 * i + 2] = flag[2] ? s[0] : s[2];
                px[4 * i + 3] = 255;
            }
            if (flag[2]) {
                heights = malloc((size_t)w * h * sizeof *heights);
                for (size_t i = 0; i < (size_t)w * h; i++) heights[i] = (uint16_t)(d[p + 4 * i + 2] << 8 | d[p + 4 * i + 3]);
            }
        }
    }
    if (!px) {
        say("water: %s has no description map", wn);
        fmt_buf_free(&b);
        return;
    }
    const int n = g_nwater++;
    glGenTextures(1, &g_water[n].desc);
    glBindTexture(GL_TEXTURE_2D, g_water[n].desc);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    free(px);
    fmt_buf_free(&b);
    const float tile = models_material_value(ma, "usr_river_tile_multiplier", 1.0f);
    int levels = 1; /* the clipmap levels that cover the surface; a lake's wave map repeats 2^levels times across it */
    while (levels < 9 && 64.0f * (1 << (levels - 1)) < (sx > sz ? sx : sz)) levels++;
    const float repeats = (float)(1 << levels);
    g_water[n].river = flow != NULL;
    g_water[n].flow_rate = fmt_entity_float(e, "FlowRate", 0);
    g_water[n].wave_scale = models_material_value(ma, "usr_wave_scale", 0.2f);
    const int G = heights ? 160 : 32; /* a flat lake needs few points; a river follows its bed */
    float(*v)[7] = malloc((size_t)(G + 1) * (G + 1) * sizeof *v);
    uint16_t* idx = malloc((size_t)G * G * 6 * sizeof *idx);
    for (int j = 0; j <= G; j++)
        for (int i = 0; i <= G; i++) {
            float* q = v[j * (G + 1) + i];
            const float x = ((float)i / G - 0.5f) * sx, z = ((float)j / G - 0.5f) * sz;
            float y = 0;
            if (heights) y = heights[(j * (h - 1) / G) * w + i * (w - 1) / G] / 65535.0f * hscale + hoff;
            for (int k = 0; k < 3; k++) q[k] = m[k] * x + m[4 + k] * y + m[8 + k] * z + m[12 + k];
            q[3] = (float)i / G;
            q[4] = (float)j / G;
            if (flow) { /* bilinear, as the vertex program's sample */
                const float fx = q[3] * fw - 0.5f, fy = q[4] * fh - 0.5f;
                const int x0 = (int)floorf(fx), y0 = (int)floorf(fy);
                float uv[2] = {0, 0};
                for (int c = 0; c < 4; c++) {
                    int x = x0 + (c & 1), y1 = y0 + (c >> 1);
                    x = x < 0 ? 0 : x >= fw ? fw - 1 : x;
                    y1 = y1 < 0 ? 0 : y1 >= fh ? fh - 1 : y1;
                    const float wt = ((c & 1) ? fx - x0 : 1 - (fx - x0)) * ((c >> 1) ? fy - y0 : 1 - (fy - y0));
                    uint16_t t[2];
                    memcpy(t, flow + 4 * ((size_t)y1 * fw + x), 4);
                    uv[0] += half_float(t[0]) * wt, uv[1] += half_float(t[1]) * wt;
                }
                q[5] = uv[0] * tile, q[6] = uv[1] * tile;
            } else {
                q[5] = q[3] * repeats, q[6] = q[4] * repeats;
            }
        }
    int ni = 0;
    for (int j = 0; j < G; j++)
        for (int i = 0; i < G; i++) {
            const int a = j * (G + 1) + i, c = a + G + 1;
            const int t[6] = {a, c, a + 1, a + 1, c, c + 1};
            for (int k = 0; k < 6; k++) idx[ni++] = (uint16_t)t[k];
        }
    g_water[n].ni = ni;
    glGenBuffers(1, &g_water[n].vbo);
    glBindBuffer(GL_ARRAY_BUFFER, g_water[n].vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(G + 1) * (G + 1) * sizeof *v, v, GL_STATIC_DRAW);
    glGenBuffers(1, &g_water[n].ibo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g_water[n].ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)ni * sizeof *idx, idx, GL_STATIC_DRAW);
    free(v);
    free(idx);
    free(heights);
    for (int i = 0; i < 2; i++) {
        float* c = g_water[n].colour[i];
        float* r = g_water[n].refl[i];
        models_material_vector(ma, i ? "usr_water_color_b" : "usr_water_color_a", c);
        r[0] = 0.1f, r[1] = 0.3f, r[2] = 1.0f;
        models_material_vector(ma, i ? "usr_reflection_color_b" : "usr_reflection_color_a", r);
        c[3] = models_material_value(ma, i ? "usr_amount_of_water_color_b" : "usr_amount_of_water_color_a", 0);
        r[3] = models_material_value(ma, i ? "usr_amount_of_refl_color_b" : "usr_amount_of_refl_color_a", 0.1f);
    }
    say("water: %s %.0f x %.0f at %.0f %.0f %.0f%s %.1f %.1f", wn, sx, sz, m[12], m[13], m[14], flag[2] ? ", heights" : "", hscale, hoff);
}

static void water_program(void) {
    static const char* vs =
        "attribute vec3 p; attribute vec2 t; attribute vec2 f; uniform mat4 vp; uniform vec3 eye; uniform vec3 sun; uniform vec4 fog;"
        "uniform vec3 fc0; uniform vec3 fc1; uniform vec2 scroll;"
        "varying mediump vec2 uv; varying highp vec2 wuv; varying mediump vec3 view; varying lowp vec4 haze;"
        "void main() { gl_Position = vp * vec4(p, 1.0); uv = t; wuv = f - scroll; vec3 d = eye - p; float dist = length(d); view = d * 0.001;"
        "  float g = clamp((dist - fog.x) / max(fog.y - fog.x, 1.0), 0.0, 1.0);"
        "  haze = vec4(fc0, clamp(g * (fog.w - fog.z) + fog.z, 0.0, 1.0)); }";
    /* w: the wave map's range, wave scale, river */
    static const char* fs =
        "precision mediump float; uniform sampler2D s; uniform sampler2D o; uniform samplerCube k; uniform vec4 c[2]; uniform vec4 r[2];"
        "uniform vec3 w;"
        "varying mediump vec2 uv; varying highp vec2 wuv; varying mediump vec3 view; varying lowp vec4 haze;"
        "void main() { vec4 t = texture2D(s, uv); if (t.g < 0.004) discard;"
        "  vec3 v = normalize(view); float dist = length(view) * 1000.0;"
        "  vec3 a = (texture2D(o, wuv).rgb - 0.502) * 2.0 * w.x; vec3 b = (texture2D(o, wuv * 4.0).rgb - 0.502) * 2.0 * w.x;"
        "  float A, B;"
        "  if (w.z > 0.5) { A = 2.5 * t.g * w.y * max(1.0 - dist / 150.0, 0.0); B = 5.0 * t.g * w.y * max(1.0 - dist / 250.0, 0.2); }"
        "  else { float l = max(1.0 - dist / 256.0, 0.0); A = B = 2.5 * t.g * w.y * max(l * l, 0.00001); }"
        "  vec3 n = normalize(vec3(-(A * a.x + B * b.x), 1.0, A * a.y + B * b.y));"
        "  float h = A * a.z + B * b.z; float foam = clamp(max((h - 0.2) * n.y * 0.25, (h - 0.5) * n.y), 0.0, 1.0);"
        "  float nv = dot(v, n); vec3 ray = n * (2.0 * nv) - v; float m = 1.0 - nv;"
        "  float fres = min(max(1.0 - 20.0 * foam, 0.05), m * m * m * m * m * 0.9796 + 0.0204) * min(ray.y + 1.0, 1.0);"
        "  float wa = w.z > 0.5 ? 1.0 - t.b : t.b; vec4 col = mix(c[1], c[0], wa); vec4 tint = mix(r[1], r[0], wa);"
        "  vec3 base = col.rgb * col.a;"
        "  vec3 sky = textureCube(k, ray).rgb * 4.0; vec3 high = max(sky - 1.0, 0.0);"
        "  vec3 lit = high * max(vec3(0.5), high * 0.05) + mix(sky - high, tint.rgb, tint.a);"
        "  vec3 out_ = mix(base, lit, fres) + max(2.0 * n.x, foam);"
        "  gl_FragColor = vec4(mix(out_, haze.rgb, haze.a), 1.0); }";
    const char* text[2] = {vs, fs};
    const GLuint p = glCreateProgram();
    for (int i = 0; i < 2; i++) {
        GLuint s = glCreateShader(i ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
        exposure_source(s, text[i]);
        glCompileShader(s);
        glAttachShader(p, s);
    }
    glBindAttribLocation(p, 0, "p");
    glBindAttribLocation(p, 2, "t");
    glBindAttribLocation(p, 3, "f");
    glLinkProgram(p);
    exposure_program(p);
    g_wp.prog = p;
    g_wp.vp = glGetUniformLocation(p, "vp");
    g_wp.eye = glGetUniformLocation(p, "eye");
    g_wp.sun = glGetUniformLocation(p, "sun");
    g_wp.fog = glGetUniformLocation(p, "fog");
    g_wp.fc0 = glGetUniformLocation(p, "fc0");
    g_wp.fc1 = glGetUniformLocation(p, "fc1");
    g_wp.c = glGetUniformLocation(p, "c");
    g_wp.scroll = glGetUniformLocation(p, "scroll");
    g_wp.w = glGetUniformLocation(p, "w");
    g_wp.r = glGetUniformLocation(p, "r");
    glUseProgram(p);
    glUniform1i(glGetUniformLocation(p, "k"), 1);
    glUniform1i(glGetUniformLocation(p, "o"), 2);
    glGenTextures(1, &g_wp.waves);
    glBindTexture(GL_TEXTURE_2D, g_wp.waves);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, WAVES_N, WAVES_N, 0, GL_RGB, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
}

static void water_draw(const float vp[16], const float eye[3]) {
    if (!g_nwater || !g_wp.cube) return;
    glUseProgram(g_wp.prog);
    glUniformMatrix4fv(g_wp.vp, 1, GL_FALSE, vp);
    glUniform3fv(g_wp.eye, 1, eye);
    ground_haze(g_wp.sun, g_wp.fog, g_wp.fc0, g_wp.fc1);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_CUBE_MAP, g_wp.cube);
    static uint8_t map[WAVES_N * WAVES_N * 3];
    static struct timespec start;
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    if (!start.tv_sec) start = now;
    const double time = (double)(now.tv_sec - start.tv_sec) + (now.tv_nsec - start.tv_nsec) * 1e-9;
    waves_update((float)time, map);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, g_wp.waves);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, WAVES_N, WAVES_N, GL_RGB, GL_UNSIGNED_BYTE, map);
    glActiveTexture(GL_TEXTURE0);
    glDisableVertexAttribArray(1);
    glEnableVertexAttribArray(3);
    for (int i = 0; i < g_nwater; i++) {
        glBindTexture(GL_TEXTURE_2D, g_water[i].desc);
        glUniform4fv(g_wp.c, 2, g_water[i].colour[0]);
        glUniform2f(g_wp.scroll, g_water[i].river ? (float)fmod(time * g_water[i].flow_rate, 1.0) : 0, 0);
        glUniform3f(g_wp.w, waves_range(), g_water[i].wave_scale, (float)g_water[i].river);
        glUniform4fv(g_wp.r, 2, g_water[i].refl[0]);
        glBindBuffer(GL_ARRAY_BUFFER, g_water[i].vbo);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g_water[i].ibo);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 28, (const void*)0);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 28, (const void*)12);
        glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, 28, (const void*)20);
        glDrawElements(GL_TRIANGLES, g_water[i].ni, GL_UNSIGNED_SHORT, 0);
    }
    glDisableVertexAttribArray(3);
    glEnableVertexAttribArray(1);
}

/* ---- the event boards ----
 * The game draws the event's poster and text just in front of each board's face (the model's binding 0), facing the middle of
 * the compound; the sizes are OpenReflex's measurements of it (OpenStatusBoards.cs). */
static struct { float c[4][3]; } g_board[4];
static int g_nboards;
static unsigned g_board_tex;
static GLuint g_board_prog;
static GLint g_board_m;
void scenery_board_picture(unsigned texture) { g_board_tex = texture; }
static void board_face(const kind* d, const float m[16]) {
    if (g_nboards == 4 || !d->m->nlods || !d->m->lods[0].count) return;
    const fmt_model_binding* bd = &d->m->bindings[d->m->lods[0].first];
    const fmt_surface* s = &d->s.s[bd->surface];
    if (s->nverts <= 2 || s->nverts > 4096) return;
    float* p = malloc((size_t)s->nverts * 3 * sizeof *p);
    float mid[3] = {0};
    for (int i = 0; i < s->nverts; i++) {
        float q[3];
        apply(d->m->nodes[bd->node].world, s->pos + 3 * i, 1, q);
        apply(m, q, 1, p + 3 * i);
        for (int k = 0; k < 3; k++) mid[k] += p[3 * i + k] / s->nverts;
    }
    /* the face stands upright: its width runs along the direction its vertices spread furthest on the ground */
    float ax = 1, az = 0, far = 0;
    for (int i = 0; i < s->nverts; i++)
        for (int j = i + 1; j < s->nverts; j++) {
            const float x = p[3 * j] - p[3 * i], z = p[3 * j + 2] - p[3 * i + 2], l = x * x + z * z;
            if (l > far) far = l, ax = x, az = z;
        }
    if (far <= 0) { free(p); return; }
    ax /= sqrtf(far), az /= sqrtf(far);
    float nx = -az, nz = ax;
    if (nx * -mid[0] + nz * -mid[2] < 0) nx = -nx, nz = -nz; /* towards the middle */
    const float rx = -nz, rz = nx;                           /* the viewer's right */
    float r0 = 1e9f, r1 = -1e9f, u0 = 1e9f, u1 = -1e9f, out = 0;
    for (int i = 0; i < s->nverts; i++) {
        const float x = p[3 * i] - mid[0], y = p[3 * i + 1] - mid[1], z = p[3 * i + 2] - mid[2];
        const float r = x * rx + z * rz, n = x * nx + z * nz;
        if (r < r0) r0 = r;
        if (r > r1) r1 = r;
        if (y < u0) u0 = y;
        if (y > u1) u1 = y;
        if (n > out) out = n;
    }
    free(p);
    const float cr = (r0 + r1) / 2, cu = (u0 + u1) / 2, hw = (r1 - r0) / 2 * 0.965f, hh = (u1 - u0) / 2 * 0.94f;
    static const float side[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
    for (int i = 0; i < 4; i++) {
        float* v = g_board[g_nboards].c[i];
        const float r = cr + side[i][0] * hw;
        v[0] = mid[0] + rx * r + nx * (out + 0.15f);
        v[1] = mid[1] + cu + side[i][1] * hh;
        v[2] = mid[2] + rz * r + nz * (out + 0.15f);
    }
    g_nboards++;
}
static void boards_draw(const float vp[16]) {
    if (!g_board_tex || !g_nboards) return;
    if (!g_board_prog) {
        const char* text[2] = {"attribute vec3 p; attribute vec2 t; uniform mat4 m; varying vec2 uv; void main() { uv = t; gl_Position = m * vec4(p, 1.0); }",
                               "precision mediump float; uniform sampler2D tex; varying vec2 uv; void main() { gl_FragColor = texture2D(tex, uv); }"};
        g_board_prog = glCreateProgram();
        for (int i = 0; i < 2; i++) {
            const GLuint sh = glCreateShader(i ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
            glShaderSource(sh, 1, &text[i], NULL);
            glCompileShader(sh);
            glAttachShader(g_board_prog, sh);
        }
        glBindAttribLocation(g_board_prog, 0, "p");
        glBindAttribLocation(g_board_prog, 1, "t");
        glLinkProgram(g_board_prog);
        g_board_m = glGetUniformLocation(g_board_prog, "m");
    }
    static const float uv[8] = {0, 0, 1, 0, 1, 1, 0, 1};
    glUseProgram(g_board_prog);
    glUniformMatrix4fv(g_board_m, 1, GL_FALSE, vp);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, g_board_tex);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    for (int i = 0; i < g_nboards; i++) {
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, g_board[i].c);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 0, uv);
        glDrawArrays(GL_TRIANGLE_FAN, 0, 4);
    }
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

int scenery_load(const char* level, const char* activity) {
    static const char* types[] = {"ModelRSData", "CollisionRSData", "PhysicsRSData", "DropGateRSData", "PopUpBaleRSData",
                                  "PopDownBaleRSData", "ScrollingTextureRSData", "MassiveAdEntityRSData", "LeaderBoardRSData"};
    g_lv = fmt_level_open(models_install(), level);
    fmt_scene* sc = g_lv ? fmt_level_scene(g_lv) : NULL;
    const int sub = sc && fmt_level_base_subscene(g_lv) ? fmt_scene_find_subscene(sc, fmt_level_base_subscene(g_lv)) : -1;
    if (sub < 0) { say("scenery: no scene for %s", level); return 0; }
    int placed = 0;
    int subs[2] = {sub, -1};
    if (g_settings.extras && activity && activity[0]) {
        const char* own = fmt_level_activity_subscene(g_lv, activity);
        const int q = own ? fmt_scene_find_subscene(sc, own) : -1;
        if (q >= 0 && q != sub) subs[1] = q;
    }
    int total = 0;
    for (int q = 0; q < 2; q++)
        if (subs[q] >= 0) { int c = 0; fmt_scene_entities(sc, subs[q], &c); total += c; }
    g_prop = calloc((size_t)total + 1, sizeof *g_prop);
    screens_reset(); /* before anything asks for a texture */
    for (int q = 0; q < 2; q++) {
        int n = 0;
        const fmt_entity* e = subs[q] < 0 ? NULL : fmt_scene_entities(sc, subs[q], &n);
        for (int i = 0; i < n; i++) {
            if (!e[i].type || strcmp(e[i].type, "VideoEntityRSData")) continue;
            const char* video = fmt_entity_asset(&e[i], "Bink Video Asset");
            const char* target = fmt_entity_asset(&e[i], "Texture To Override");
            if (video && target) screens_add(target, video);
        }
    }
    for (int q = 0; q < 2; q++) {
        if (subs[q] < 0) continue;
        int n = 0;
        const fmt_entity* e = fmt_scene_entities(sc, subs[q], &n);
        for (int i = 0; i < n; i++) {
            int is = 0;
            for (unsigned t = 0; e[i].type && t < sizeof types / sizeof *types; t++) is |= !strcmp(e[i].type, types[t]);
            const int crowd = g_settings.people && e[i].type && !strcmp(e[i].type, "BillboardCrowdRSData");
            if (g_settings.water && e[i].type && !strcmp(e[i].type, "WaterSystemRSData")) water_load(&e[i]);
            if (e[i].type && !strcmp(e[i].type, "ForestSystemRSData")) forest_load(g_lv, fmt_entity_asset(&e[i], "ForestAsset"));
            if (g_settings.sky && !g_sky.ni && e[i].type && !strcmp(e[i].type, "SkyRSData")) {
                const char* dome = fmt_entity_asset(&e[i], "ModelAsset");
                if (dome && dome[0]) sky_load(&e[i], dome);
            }
            if (g_settings.sky && !g_sun.ni && e[i].type && !strcmp(e[i].type, "CameraFacingEntityRSData")) {
                const char* card = fmt_entity_asset(&e[i], "ModelAsset");
                float place[16];
                if (card && card[0] && !fmt_entity_matrix(&e[i], place)) sun_load(&e[i], card, place);
            }
            /* looping set pieces that stay where they are (flags, markers, checkpoints, boats) stand in their first pose. The rest
             * move (the sky crane, helicopters) or are people, and are not shown */
            if (!is && g_settings.extras && e[i].type && !strcmp(e[i].type, "AnimEntitySingleAnimLoopRSData")) {
                const char* n = fmt_entity_asset(&e[i], "ModelAsset");
                static const char* const these[] = {"Flag", "MG_WP_", "Marker", "Boat", "SectionBanner"};
                for (unsigned t = 0; n && t < sizeof these / sizeof *these; t++) is |= strstr(n, these[t]) != NULL;
                if (n && strstr(n, "Person")) is = 0;
            }
            const char* model = is || crowd ? fmt_entity_asset(&e[i], "ModelAsset") : NULL;
            float m[16];
            if (!model || !model[0] || fmt_entity_matrix(&e[i], m)) continue;
            /* the lot's tutorial arrows and road flares are only shown by the tutorials */
            const char* own_name = fmt_entity_string(&e[i], "Name");
            if (own_name && !strncmp(own_name, "TUT", 3) && !strcmp(level, "UI_Compound")) continue;
            const int k = kind_of(model);
            if (k < 0 || !g_kind[k].m->nlods) continue;
            placed++;
            if (strstr(model, "UI_COM_SBoard")) board_face(&g_kind[k], m);
            if (crowd) crowd_place(&e[i], &g_kind[k], m);
            else if (!strcmp(e[i].type, "PhysicsRSData") || !strcmp(e[i].type, "PopUpBaleRSData") || !strcmp(e[i].type, "PopDownBaleRSData") || !strcmp(e[i].type, "DropGateRSData")) place_prop(&e[i], k, m);
            else if (q == 1 && !strcmp(e[i].type, "ModelRSData")) place_prop(&e[i], k, m); /* a script may hide or move it */
            else place_static(&e[i], &g_kind[k], m);
        }
    }
    long tris = 0;
    for (int i = 0; i < g_nbatch; i++) {
        tris += g_batch[i].m[0].ni / 3;
        upload(&g_batch[i].m[0]);
        upload(&g_batch[i].m[1]);
    }
    for (int i = 0; i < 12; i++) program_build(i);
    if (g_nwater) {
        water_program();
        for (int q = 0; q < 2; q++) {
            if (subs[q] < 0) continue;
            int n = 0;
            const fmt_entity* e = fmt_scene_entities(sc, subs[q], &n);
            for (int i = 0; i < n && !g_wp.cube; i++)
                if (e[i].type && !strcmp(e[i].type, "AmbientDirectionalLightRSData")) water_cube(fmt_entity_asset(&e[i], "_ReflectionMap"));
        }
    }
    say("scenery: %d crowd blocks", g_nseats);
    say("scenery: %d placed, %d models, %d batches (%ld k triangles), %d movable", placed, g_nkind, g_nbatch, tris / 1000, g_nprop);
    return placed > 0;
}

/* forget the level (the practice lot, before the event's is loaded); its GL objects are left, once a run */
void scenery_reset(void) {
    g_nboards = 0;
    g_board_tex = 0;
    g_board_prog = 0;

    g_batch = NULL, g_nbatch = g_cbatch = 0;
    memset(g_kind, 0, sizeof g_kind), g_nkind = 0;
    g_prop = NULL, g_nprop = 0, g_nwhere = -1;
    g_lv = NULL;
    g_seats = NULL, g_nseats = g_cseats = 0;
    memset(&g_sun, 0, sizeof g_sun);
    memset(&g_sky, 0, sizeof g_sky);
    g_nwater = 0;
    g_wp.cube = 0;
    forest_reset();
}

/* the core's live props: where they are now and whether they are shown */
static void props_update(const rx_prop* live, int total) {
    int* where = g_where;
    int n = g_nwhere;
    if (total != n) {
        g_nwhere = n = total;
        for (int i = 0; i < n; i++) {
            where[i] = -1;
            for (int k = 0; k < g_nprop; k++)
                if (g_prop[k].entity == live[i].entity_id) { where[i] = k; break; }
        }
    }
    for (int i = 0; i < n; i++) {
        if (where[i] < 0) continue;
        memcpy(g_prop[where[i]].m, live[i].matrix, 64);
        g_prop[where[i]].shown = (live[i].flags & 1) != 0;
    }
}

void scenery_scripted(const struct rx_scenario_model* list, int n) {
    for (int i = 0; i < n; i++)
        for (int k = 0; k < g_nprop; k++)
            if (g_prop[k].entity == list[i].entity_id) {
                memcpy(g_prop[k].m, list[i].matrix, 64);
                g_prop[k].shown = list[i].drawn != 0;
                break;
            }
}

/* the start gates swing together: `turn` is the core gate's rotation from its rest, in the gate's own space */
void scenery_gates(const float turn[16]) {
    for (int i = 0; i < g_nprop; i++) {
        prop* p = &g_prop[i];
        if (!p->gate) continue;
        for (int r = 0; r < 4; r++)
            for (int c = 0; c < 4; c++)
                p->m[r * 4 + c] = turn[r * 4] * p->rest[c] + turn[r * 4 + 1] * p->rest[4 + c] + turn[r * 4 + 2] * p->rest[8 + c] + turn[r * 4 + 3] * p->rest[12 + c];
    }
}

/* a start line actor's model and materials, from the level */
static void actor_load(int which, const char* model, int entity, unsigned shirt) {
    fmt_scene* sc = fmt_level_scene(g_lv);
    const int sub = fmt_scene_find_subscene(sc, fmt_level_base_subscene(g_lv));
    int n = 0;
    const fmt_entity* e = fmt_scene_entities(sc, sub, &n);
    int at = 0;
    while (at < n && (int)e[at].id != entity) at++;
    const int k = kind_of(model);
    if (k < 0 || !g_kind[k].m->nlods) { say("actor %s: no model", model); return; }
    const kind* d = &g_kind[k];
    const fmt_model_lod* L = &d->m->lods[0];
    int skinned = 0;
    for (unsigned j = 0; j < L->count; j++) {
        const fmt_model_binding* bd = &d->m->bindings[L->first + j];
        const fmt_surface* s = &d->s.s[bd->surface];
        look l = {0, 0};
        if (at < n) l = look_of(&e[at], (int)j, bd->material);
        else {
            const fmt_asset* a = fmt_level_find_asset(g_lv, bd->material, "material");
            if (a) models_dress(a, &l.tex, &l.alpha);
        }
        skinned += s->skinned != 0;
        if (shirt && strstr(bd->material, "ArmSkin")) l.tex = shirt;
        models_actor_piece(which, d->m, s, bd->node, l.tex, l.alpha);
    }
    say("actor %s: %u surfaces (%d skinned), %d nodes, entity %s", model, L->count, skinned, d->m->nnodes, at < n ? "found" : "not in the scene");
}

void scenery_actor(int which, const char* model, int entity) { actor_load(which, model, entity, 0); }
void scenery_crew(int which, const char* model, unsigned shirt) { actor_load(which, model, -1, shirt); }

static int outside(const float m[16], const float lo[3], const float hi[3]) {
    int out[5] = {0};
    for (int i = 0; i < 8; i++) {
        const float x = i & 1 ? hi[0] : lo[0], y = i & 2 ? hi[1] : lo[1], z = i & 4 ? hi[2] : lo[2];
        const float cx = m[0] * x + m[4] * y + m[8] * z + m[12], cy = m[1] * x + m[5] * y + m[9] * z + m[13];
        const float cw = m[3] * x + m[7] * y + m[11] * z + m[15];
        out[0] += cx < -cw; out[1] += cx > cw; out[2] += cy < -cw; out[3] += cy > cw; out[4] += cw < 0;
    }
    for (int k = 0; k < 5; k++)
        if (out[k] == 8) return 1;
    return 0;
}
static int g_calls;
int scenery_calls(void) { const int n = g_calls; g_calls = 0; return n; }
static void mesh_draw(const mesh* m) {
    g_calls++;
    glBindBuffer(GL_ARRAY_BUFFER, m->vbo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m->ibo);
    const svert* at = 0;
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(svert), at->p);
    glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(svert), at->c);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(svert), at->uv);
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(svert), at->uv1);
    glDrawElements(GL_TRIANGLES, m->ni, GL_UNSIGNED_SHORT, 0);
}

static void bind_look(const look* l) {
    if (l->mask) {
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, l->mask);
        glActiveTexture(GL_TEXTURE0);
    }
    if (l->grain) {
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, l->grain);
        glActiveTexture(GL_TEXTURE0);
    }
    glBindTexture(GL_TEXTURE_2D, l->tex);
}
static int draw_pass(int alpha, const float vp[16], const float eye[3]) {
    static const float identity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    int tris = 0;
        glUseProgram(g_pr[alpha].p);
        glUniformMatrix4fv(g_pr[alpha].vp, 1, GL_FALSE, vp);
        glUniform3fv(g_pr[alpha].eye, 1, eye);
        ground_haze(g_pr[alpha].sun, g_pr[alpha].fog, g_pr[alpha].fc0, g_pr[alpha].fc1);
        glUniformMatrix4fv(g_pr[alpha].world, 1, GL_FALSE, identity);
        for (int i = 0; i < g_nbatch; i++) {
            const batch* b = &g_batch[i];
            if (b->l.alpha != alpha) continue;
            const float dx = fmaxf(fmaxf(b->lo[0] - eye[0], eye[0] - b->hi[0]), 0), dz = fmaxf(fmaxf(b->lo[2] - eye[2], eye[2] - b->hi[2]), 0);
            const float d2 = dx * dx + dz * dz, reach = b->reach * 250.0f * (b->small ? g_settings.small_object_distance : 1);
            if (d2 > reach * reach || outside(vp, b->lo, b->hi)) continue;
            const mesh* m = &b->m[d2 >= b->lod_at * b->lod_at * g_settings.detail_distance * g_settings.detail_distance ? 1 : 0];
            if (!m->ni) continue;
            bind_look(&b->l);
            if (alpha == 4 || (alpha >= 6 && alpha <= 8)) glBlendFunc(GL_SRC_ALPHA, b->l.add ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
            if (alpha == 8) glUniform1f(g_pr[8].bright, b->l.bright);
            if (alpha == 5) glUniform1f(g_pr[5].bright, b->l.bright);
            mesh_draw(m);
            tris += m->ni / 3;
        }
        for (int i = 0; i < g_nprop; i++) {
            const prop* p = &g_prop[i];
            const kind* k = &g_kind[p->kind];
            if (!p->shown) continue;
            const float dx = p->m[12] - eye[0], dz = p->m[14] - eye[2], d2 = dx * dx + dz * dz;
            const float draw = k->draw * (k->radius < SMALL_RADIUS ? g_settings.small_object_distance : 1);
            if (d2 > draw * draw) continue;
            const float lo[3] = {p->m[12] - k->radius, p->m[13] - k->radius, p->m[14] - k->radius};
            const float hi[3] = {p->m[12] + k->radius, p->m[13] + k->radius, p->m[14] + k->radius};
            if (outside(vp, lo, hi)) continue;
            const float at = k->lod_at * g_settings.detail_distance;
            const int lod = d2 >= at * at;
            for (int j = 0; j < p->nparts; j++) {
                const part* t = &p->parts[j];
                if (t->l.alpha != alpha || !t->m[lod].ni) continue;
                glUniformMatrix4fv(g_pr[alpha].world, 1, GL_FALSE, p->m);
                bind_look(&t->l);
                if (alpha == 5) glUniform1f(g_pr[5].bright, t->l.bright);
                if (alpha == 4 || (alpha >= 6 && alpha <= 8)) glBlendFunc(GL_SRC_ALPHA, t->l.add ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
                if (alpha == 8) glUniform1f(g_pr[8].bright, t->l.bright);
                mesh_draw(&t->m[lod]);
                tris += t->m[lod].ni / 3;
            }
        }
    return tris;
}

int scenery_draw(const rx_prop* live, int nlive, const float vp[16], const float eye[3]) {
    screens_update();
    int tris = 0;
    props_update(live, nlive);
    glEnableVertexAttribArray(2);
    glEnableVertexAttribArray(3);
    for (int alpha = 0; alpha < 3; alpha++) tris += draw_pass(alpha, vp, eye);
    tris += draw_pass(5, vp, eye);
    tris += draw_pass(9, vp, eye);
    tris += draw_pass(10, vp, eye);
    tris += draw_pass(11, vp, eye);
    tris += forest_draw(vp, eye);
    water_draw(vp, eye);
    glDisableVertexAttribArray(3);
    boards_draw(vp);
    tris += crowd_draw(vp, eye);
    sky_draw(vp, eye);
    sun_draw(vp);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    tris += draw_pass(3, vp, eye);
    glDepthMask(GL_FALSE); /* light does not hide what is behind it */
    glEnableVertexAttribArray(3);
    tris += draw_pass(4, vp, eye);
    for (int alpha = 6; alpha < 9; alpha++) tris += draw_pass(alpha, vp, eye);
    glDisableVertexAttribArray(3);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glDisableVertexAttribArray(2);
    return tris;
}
