static void bake_note(int i, const char* binding);
#include "models_noted.c"  /* build.sh: the viewer's models.c, with the name each surface asks for noted */
#include "bake.h"
_Static_assert(sizeof(mvert) == sizeof(pack_skin), "same vertex");
float g_at_distance; /* which of the levels of detail */
static void one(const piece* set, int n, int rider) {
    for (int i = 0; i < n; i++) {
        const piece* pc = &set[i];
        if (g_at_distance < pc->from || (pc->until > 0 && g_at_distance >= pc->until) || !pc->tex) continue;
        static pack_piece o; memset(&o, 0, sizeof o);
        o.tex = pack_texture(pc->tex, pc->tint[3] > 0 ? pc->tint : NULL, 1, 0);
        o.cut = pc->alpha; o.rider = rider; o.nbones = pc->nbones;
        o.nv = g_glbuf[pc->vbo].n / sizeof(mvert); o.ni = pc->nindex;
        for (int k = 0; k < pc->nbones; k++) { o.node[k] = pc->node[k]; memcpy(o.local[k], pc->local[k], 64); }
        pack_piece_add(&o, (const pack_skin*)g_glbuf[pc->vbo].d, (const uint16_t*)g_glbuf[pc->ibo].d);
    }
}
static unsigned g_first; /* pieces packed before this set */
int body_out(int rider) { /* after models_build: its pieces; how many */
    extern unsigned bodies_count(void); const unsigned was = bodies_count(); one(rider ? g_rider : g_bike, rider ? g_nrider : g_nbike, rider); return bodies_count() - was;
}
void body_facts(body_set* s, float rest[96][16]) {
    if (s->rider) { s->floor = g_rider_floor; s->nodes = 0; return; }
    s->floor = g_bike_floor; s->xmax = g_bike_xmax; s->zmax = g_bike_zmax; s->is_mx = g_is_mx; s->nodes = g_bike_nodes; memcpy(rest, g_bike_rest, g_bike_nodes * 64);
}
int body_skeleton(float rest[96][16], char name[96][48], int parent[96]) { memcpy(rest, g_rider_rest, sizeof g_rider_rest); memcpy(name, g_rider_name, sizeof g_rider_name); memcpy(parent, g_rider_parent, sizeof g_rider_parent); return g_rider_nodes; }
void body_forget(void) { glDeleteTextures(0, NULL); for (int i = 0; i < g_ntex; i++) glDeleteTextures(1, &g_tex[i].tex); g_ntex = 0; }
int body_gear_type(int gear) { gar_item it; return events_gear(gear, &it) ? it.type : -1; }
void body_lods(void) { /* tools: what each detail level holds */
    for (int r = 0; r < 2; r++) { const piece* s = r ? g_rider : g_bike; const int n = r ? g_nrider : g_nbike; float seen[16]; int k = 0;
        for (int i = 0; i < n; i++) { int j = 0; while (j < k && seen[j] != s[i].from) j++; if (j == k) seen[k++] = s[i].from; }
        for (int j = 0; j < k; j++) { int np = 0, nv = 0, ni = 0; for (int i = 0; i < n; i++) if (s[i].from == seen[j]) np++, nv += g_glbuf[s[i].vbo].n / sizeof(mvert), ni += s[i].nindex; printf("LOD %s from %.0f ft: %d pieces, %d vertices, %d triangles\n", r ? "rider" : "bike", seen[j], np, nv, ni / 3); } }
}
int x_material_textures(const void* material, char names[][96], int most) {
    fmt_material* m = material_open(material); int n = 0;
    for (; m && n < (int)m->ntextures && n < most; n++) snprintf(names[n], 96, "%s", m->textures[n].name ? m->textures[n].name : "-");
    fmt_material_free(m); return n;
}
/* ---- parts.c: a vehicle's surfaces with the names of what they wear, and a part's materials ---- */
static char g_bound[MAXPIECES][96];
static void bake_note(int i, const char* binding) { snprintf(g_bound[i], sizeof g_bound[i], "%s", binding); }
int x_nbike(void) { return g_nbike; }
int x_surface(int i, int level, pack_piece* o, const pack_skin** v, const uint16_t** ix, char* binding, float* floor, float* xmax, float* zmax) { /* 0: not at this distance */
    static const float at[3] = {0, 50, 130}; const piece* pc = &g_bike[i]; if (at[level] < pc->from || (pc->until > 0 && at[level] >= pc->until)) return 0;
    memset(o, 0, sizeof *o); o->nbones = pc->nbones; o->nv = g_glbuf[pc->vbo].n / sizeof(mvert); o->ni = pc->nindex; for (int k = 0; k < pc->nbones; k++) { o->node[k] = pc->node[k]; memcpy(o->local[k], pc->local[k], 64); }
    *v = (const pack_skin*)g_glbuf[pc->vbo].d; *ix = (const uint16_t*)g_glbuf[pc->ibo].d; strcpy(binding, g_bound[i]); *floor = 1e9f; *xmax = *zmax = -1e9f; if (pc->from) return 1;
    float m[16]; mul(pc->local[0], g_bike_rest[pc->node[0]], m); const mvert* q = (const mvert*)*v;
    for (uint32_t k = 0; k < o->nv; k++) { const float* p = q[k].pos; const float x = p[0] * m[0] + p[1] * m[4] + p[2] * m[8] + m[12], y = p[0] * m[1] + p[1] * m[5] + p[2] * m[9] + m[13], z = p[0] * m[2] + p[1] * m[6] + p[2] * m[10] + m[14]; if (y < *floor) *floor = y; if (x > *xmax) *xmax = x; if (z > *zmax) *zmax = z; }
    return 1;
}
/* the k-th material of a package: 0 when there are no more; tex ~0: none; wanted: is it one of ours */
int x_material(const char* db, const char* pkg, int k, int (*wanted)(const char*), char* name, unsigned* tex, unsigned* cut) {
    const fmt_package* p = has(db, pkg) ? package(db, pkg) : NULL;
    for (int i = 0; p && i < p->nassets; i++) { if (strcasecmp(p->assets[i].type, "material") || !wanted(p->assets[i].name) || k--) continue;
        const source src = {p, 1}; piece pc; memset(&pc, 0, sizeof pc); dress_asset(&pc, &p->assets[i], &src, 1); snprintf(name, 48, "%s", p->assets[i].name); if (strlen(p->assets[i].name) > 47) printf("long name %s\n", p->assets[i].name);
        *tex = pc.tex ? pack_texture(pc.tex, pc.tint[3] > 0 ? pc.tint : NULL, 1, 0) : ~0u; *cut = pc.alpha; return 1; }
    return 0;
}
void x_facts(int* nodes, int* mx, float rest[96][16]) { *nodes = g_bike_nodes; *mx = g_is_mx; memcpy(rest, g_bike_rest, sizeof g_bike_rest); }
/* BAKE_LOOKS=1: what the game's material asks for (seen through? alpha test? written into the depth?) beside the look it got here */
void x_note(const void* material, const char* name, int alpha, int tex) {
    if (!getenv("BAKE_LOOKS") || !material) return;
    char shader[96] = ""; models_material_shader(material, shader, sizeof shader); fmt_material* m = material_open(material); if (!m) return; uint32_t v[5] = {0}; static const int st[5] = {27, 15, 19, 20, 14};
    for (int i = 0; i < 5; i++) if (!fmt_state_get(m->states, m->nstates, st[i], &v[i])) v[i] = 99;
    printf("VALUES %s | %s | power %.3f clear %.3f opacity %.3f reflection %.3f\n", shader, name, models_material_value(material, "usr_power", -1), models_material_value(material, "usr_transperancy", -1), models_material_value(material, "usr_opacity", -1), models_material_value(material, "usr_reflection_amount", -1));
    printf("NOTE look %d tex %d blend %u test %u src %u dst %u zwrite %u | %s | %s\n", alpha, tex, v[0], v[1], v[2], v[3], v[4], shader, name); fmt_material_free(m);
}
int x_material_state(const void* material, int state, int fallback) { fmt_material* m = material_open(material); uint32_t v = 0; const int is = m && fmt_state_get(m->states, m->nstates, state, &v) ? (int)v : fallback; fmt_material_free(m); return is; }
