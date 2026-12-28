#include "models.h"
/* the lands beyond the track whose first texture is only the close-up rock: their own colour map is what is drawn, as for Cheyenne's.
 * BAKE_LOOKS=1 lists every material's textures */
void x_dress(const void* material, unsigned* tex, int* alpha);
#define models_dress x_dress
#include "scenery_all.c" /* build/bake, from the SHIELD viewer's: challenges.py */
#undef models_dress
#include "bake.h"
void x_dress(const void* material, unsigned* tex, int* alpha) {
    models_dress(material, tex, alpha);
    char shader[96] = ""; models_material_shader(material, shader, sizeof shader); char names[8][96]; const int n = x_material_textures(material, names, 8);
    for (int i = 1; i < n; i++) if (!strcmp(names[i], "FR_GI_EoWBase") || !strcmp(names[i], "PX_LA_B_EoW_Base")) { const unsigned t = models_material_texture(material, i); if (t) *tex = t; }
    if (strstr(shader, "AnimChevron")) *alpha = 12; /* chevrons: blended and unlit; their running light is 0.96 on the average, left out */
    if (getenv("BAKE_LOOKS")) { printf("LOOK %s", shader); for (int i = 0; i < n; i++) printf(" | %d %s", i, names[i]); printf("\n"); }
}
static int g_left[15], g_did[15];
static void mesh_out(const look* l, const mesh* m, float from, float until, int set) {
    if (!m->ni || from >= until) return;
    static const int8_t kinds[15] = {MESH_SOLID, MESH_CUT, MESH_SOLID, MESH_BLEND, -1, MESH_SOLID, -1, MESH_BLEND, -1, MESH_SOLID, MESH_SOLID, MESH_SOLID, MESH_BLEND, MESH_BLEND, MESH_BLEND}; /* 13: glass, seen through by the material's number; 14: by its picture */
    int kind = kinds[l->alpha];
    if (kind < 0 || !l->tex || !g_gltex[l->tex].w) { g_left[l->alpha]++; return; }
    if (l->alpha == 7 && l->add) kind = MESH_ADD;
    g_did[l->alpha]++;
    const svert* s = (const svert*)g_glbuf[m->vbo].d;
    pack_mesh o = {.kind = kind, .nv = g_glbuf[m->vbo].n / sizeof *s, .ni = m->ni, .from = from, .until = until, .set = set, .lo = {1e30f, 1e30f, 1e30f}, .hi = {-1e30f, -1e30f, -1e30f}};
    pack_vert* v = calloc(o.nv, sizeof *v);
    int lit = 0;
    for (unsigned i = 0; i < o.nv; i++) {
        memcpy(v[i].p, s[i].p, 12);
        for (int k = 0; k < 3; k++) { o.lo[k] = fminf(o.lo[k], v[i].p[k]); o.hi[k] = fmaxf(o.hi[k], v[i].p[k]); }
        const float at = l->alpha == 10 ? 2 : l->alpha == 11 ? 64 : l->alpha == 9 ? 3 : l->alpha == 14 ? l->bright : 1;
        v[i].uv[0] = s[i].uv[0] * at; v[i].uv[1] = s[i].uv[1] * at;
        float c[3] = {s[i].c[0], s[i].c[1], s[i].c[2]}, t[4], a = 255;
        if (l->alpha == 2 || l->alpha == 3 || l->alpha == 10 || l->alpha == 12) c[0] = c[1] = c[2] = 128;
        if (l->alpha == 3) a = s[i].c[3];
        if (l->alpha == 5) { /* the light map, taken at the corners */
            texel(l->grain, 0, s[i].uv1[0], s[i].uv1[1], 1, t);
            for (int k = 0; k < 3; k++) c[k] = c[k] * t[k] + t[0] * l->bright * 128;
        }
        if (l->alpha == 13) a = l->bright * 255;
        if (l->alpha == 7) { a = s[i].c[0]; c[0] = c[1] = c[2] = 128; }
        if (l->alpha == 11) { texel(l->mask, 0, s[i].uv[0], s[i].uv[1], 1, t); for (int k = 0; k < 3; k++) c[k] *= t[1] * t[2] * 0.75f; }
        uint8_t q[4]; for (int k = 0; k < 3; k++) { const float x = c[k] * (l->alpha == 12 ? 1 : g_expo); /* unlit ones keep their own colour */ q[k] = x > 255 ? 255 : x < 0 ? 0 : x; lit |= abs(q[k] - 128) > 2; }
        q[3] = a; memcpy(&v[i].c, q, 4);
    }
    o.lit = lit;
    o.tex = pack_texture(l->tex, NULL, l->alpha == 7 && l->cp[0] == 2 ? 200 : 1, l->alpha == 10);
    pack_mesh_add(&o, v, (const uint16_t*)g_glbuf[m->ibo].d);
    free(v);
}
void export_scenery(void) {
    for (int i = 0; i < g_nbatch; i++) {
        const batch* b = &g_batch[i];
        const float reach = b->reach * 250.0f * (b->small ? g_settings.small_object_distance : 1), at = b->lod_at * g_settings.detail_distance;
        mesh_out(&b->l, &b->m[0], 0, fminf(at, reach), -1);
        mesh_out(&b->l, &b->m[1], at, reach, -1);
    }
    part* sets[2048]; int n = 0;
    for (int i = 0; i < g_nprop; i++) {
        const prop* p = &g_prop[i]; const kind* k = &g_kind[p->kind];
        const float at = k->lod_at * g_settings.detail_distance, draw = k->draw * (k->radius < SMALL_RADIUS ? g_settings.small_object_distance : 1);
        int s = 0; while (s < n && sets[s] != p->parts) s++;
        if (s == n) {
            if (n == 2048) break;
            sets[n++] = p->parts;
            for (int j = 0; j < p->nparts; j++) { mesh_out(&p->parts[j].l, &p->parts[j].m[0], 0, at, s); mesh_out(&p->parts[j].l, &p->parts[j].m[1], at, 1e9f, s); }
        }
        pack_prop o = {.entity = p->entity, .set = s, .gate = p->gate, .draw = draw, .radius = k->radius};
        memcpy(o.m, p->m, 64); pack_prop_add(&o);
    }
    if (g_sky.ni && !g_sky.night && !g_sky.comp) {
        const svert* s = (const svert*)g_glbuf[g_sky.vbo].d;
        pack_mesh o = {.kind = MESH_SKY, .nv = g_glbuf[g_sky.vbo].n / sizeof *s, .ni = g_sky.ni, .until = 1e9f, .set = -1};
        pack_vert* v = calloc(o.nv, sizeof *v);
        for (unsigned i = 0; i < o.nv; i++) { memcpy(v[i].p, s[i].p, 12); memcpy(v[i].uv, s[i].uv, 8); v[i].c = 0xff808080; }
        o.tex = pack_texture(g_sky.tex, NULL, g_sky.gain * g_expo, 0);
        pack_mesh_add(&o, v, (const uint16_t*)g_glbuf[g_sky.ibo].d); free(v);
    } else if (g_sky.ni && g_sky.night) { /* ReflexOriginalSkyNight.shader, worked out once into one picture */
        const svert* s = (const svert*)g_glbuf[g_sky.vbo].d; const int nv = g_glbuf[g_sky.vbo].n / sizeof *s; float lo[2] = {1e9f, 1e9f}, hi[2] = {-1e9f, -1e9f};
        for (int i = 0; i < nv; i++) for (int k = 0; k < 2; k++) lo[k] = fminf(lo[k], s[i].uv[k]), hi[k] = fmaxf(hi[k], s[i].uv[k]);
        enum { W = 512 }; uint8_t* lv[7]; lv[0] = malloc(W * W * 4);
        for (int y = 0; y < W; y++) for (int x = 0; x < W; x++) {
            const float u = lo[0] + (hi[0] - lo[0]) * (x + 0.5f) / W, v = lo[1] + (hi[1] - lo[1]) * (y + 0.5f) / W; float w[4], k[4], m[4];
            texel(g_sky.blend, 0, u, v, 1, w); texel(g_sky.base, 0, u, v, 1, k); texel(g_sky.tex, 0, u * g_sky.r1[0] + v * g_sky.r2[0], u * g_sky.r1[1] + v * g_sky.r2[1], 1, m);
            for (int c = 0; c < 3; c++) { float b = k[c] * g_sky.gain; b += (g_sky.colour[c] - b) * w[c]; b += (g_sky.star[c] - b) * m[c] * w[c]; b *= g_expo; lv[0][(y * W + x) * 4 + c] = b >= 1 ? 255 : b <= 0 ? 0 : b * 255 + 0.5f; } lv[0][(y * W + x) * 4 + 3] = 255;
        }
        int n = 1; for (; W >> n >= 8; n++) { const int l = W >> n, q = l * 2; lv[n] = malloc(l * l * 4); for (int y = 0; y < l; y++) for (int x = 0; x < l; x++) for (int e = 0; e < 4; e++) { const uint8_t* a = lv[n - 1] + (y * 2 * q + x * 2) * 4 + e; lv[n][(y * l + x) * 4 + e] = (a[0] + a[4] + a[q * 4] + a[q * 4 + 4] + 2) / 4; } }
        pack_mesh o = {.kind = MESH_SKY, .nv = nv, .ni = g_sky.ni, .until = 1e9f, .set = -1, .tex = pack_pixels(W, W, lv, n, 0)}; pack_vert* v = calloc(nv, sizeof *v);
        for (int i = 0; i < nv; i++) { memcpy(v[i].p, s[i].p, 12); for (int k = 0; k < 2; k++) v[i].uv[k] = (s[i].uv[k] - lo[k]) / (hi[k] - lo[k]); v[i].c = 0xff808080; }
        pack_mesh_add(&o, v, (const uint16_t*)g_glbuf[g_sky.ibo].d); free(v); say("night sky, uv %.2f %.2f to %.2f %.2f", lo[0], lo[1], hi[0], hi[1]);
    } else say("sky not baked: %d triangles, night %d, comp %d", g_sky.ni / 3, g_sky.night, g_sky.comp);
    for (int i = 0; i < 15; i++) if (g_did[i] || g_left[i]) say("look %2d: %d meshes baked, %d left out", i, g_did[i], g_left[i]);
}

int export_boards(float out[4][4][3]) { memcpy(out, g_board, sizeof g_board); return g_nboards; }
