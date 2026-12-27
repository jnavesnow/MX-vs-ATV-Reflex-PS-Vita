/* ---- bikes and riders, from bodies.pack: moved by their bones here, lit as the SHIELD viewer's program does ---- */
typedef struct { body_piece d; int32_t* node; float (*local)[16]; pack_skin* v; pack_vert* still; int8_t* n; const uint16_t* i; uint32_t first; const SceGxmTexture* tex; int head; uint32_t limbs; } piece; /* limbs: how many of the indices are the rider's arms and legs, which come first */ /* still: one bone moves all of it, so the graphics chip does; n: its normals */
typedef struct { piece* p; int n; uint32_t skins, stills; pack_vert* out[3]; uint32_t* lit[3]; const body_set* bike; float rider_floor; } body;
#include "parts.h"
static struct { FILE *f, *parts; uint32_t ntex, npiece, nset, nlist; body_head h; body_tex* t; body_piece* p; body_set* s; uint32_t* l; SceGxmTexture* gx; uint8_t* have; float rest[96][16]; char name[96][48]; int32_t parent[96]; } B;
static float g_lamp[4], g_gain = 1;
/* a vehicle with parts of the player's own choice: put together from parts.pack behind what bodies.pack holds */
#define MADE_TEX 360 /* the rider's own and five others' over the network */
#define MADE_PIECES 1400
#define MADE_SETS 18
static struct { uint32_t key; int model, n, part[32]; } g_recipe[8]; static int g_recipes;
void gfx_parts(uint32_t key, int model, const int* parts, int n) {
    int i = 0; while (i < 8 && g_recipe[i].key != key) i++; if (i == 8) i = g_recipes++ % 8; if (n > 32) n = 32; g_recipe[i].key = key; g_recipe[i].model = model; g_recipe[i].n = n; memcpy(g_recipe[i].part, parts, n * sizeof *parts);
}
static void body_made_none(void) { B.ntex = B.h.ntex; B.npiece = B.h.npiece; B.nset = B.h.nset; B.nlist = B.h.nlist; }
static FILE* body_seek(uint32_t at) { FILE* f = at & PARTS_FILE ? B.parts : B.f; return f && !fseek(f, at & ~PARTS_FILE, SEEK_SET) ? f : NULL; }
/* What the menus have read of both files stays in main memory, the longest unused going first: choosing another part reads that part alone, and one seen before nothing. The races read as they always did (K.on 0).
 * Only one thread at a time is in here: the reader while K.state is 1, else the one that draws */
#define KEEP_BYTES (24u << 20)
#define KEEP_MOST 1536
typedef struct { uint32_t at, n, used; uint8_t* d; } kept;
static struct { int on, n; volatile int state; kept k[KEEP_MOST]; uint32_t bytes, clock, reads, read; SceUID file[2], go, thread; volatile int quit; body_choice want, now; } K; /* state: 0 idle, 1 reading, 2 read */
static kept* keep_find(uint32_t at, uint32_t n) { for (int i = 0; i < K.n; i++) if (K.k[i].at == at && K.k[i].n == n) { K.k[i].used = K.clock; return &K.k[i]; } return NULL; }
static uint8_t* keep_room(uint32_t at, uint32_t n) {
    while (K.n && (K.n == KEEP_MOST || K.bytes + n > KEEP_BYTES)) { int o = 0; for (int i = 1; i < K.n; i++) if (K.k[i].used < K.k[o].used) o = i; if (K.k[o].used == K.clock) break; K.bytes -= K.k[o].n; free(K.k[o].d); K.k[o] = K.k[--K.n]; }
    uint8_t* d = K.n < KEEP_MOST ? malloc(n ? n : 1) : NULL; if (!d) return NULL; K.k[K.n++] = (kept){at, n, K.clock, d}; K.bytes += n; return d;
}
static int keep_read(uint32_t at, uint32_t n, uint8_t* d) { K.reads++; K.read += n; return sceIoPread(K.file[at >> 31], d, n, at & ~PARTS_FILE) == (int)n; }
static const uint8_t* keep_get(uint32_t at, uint32_t n) {
    const kept* k = keep_find(at, n); if (k) return k->d; uint8_t* d = keep_room(at, n); if (!d) return NULL;
    if (!keep_read(at, n, d)) { free(d); K.n--; K.bytes -= n; return NULL; } return d;
}
static const uint8_t* keep_part(uint32_t at, uint32_t n) { return keep_get(at | PARTS_FILE, n); }
/* n bytes at a place, then m bytes behind them */
static int body_in(uint32_t at, void* a, uint32_t n, void* b, uint32_t m) {
    if (K.on) { const uint8_t* d = keep_get(at, n + m); if (!d) return 0; memcpy(a, d, n); if (m) memcpy(b, d + n, m); return 1; }
    FILE* f = body_seek(at); return f && fread(a, 1, n, f) == n && (!m || fread(b, 1, m, f) == m);
}
static int body_make(uint32_t key) {
    int r = 0; while (r < 8 && g_recipe[r].key != key) r++; if (r == 8 || !key) return 0; if (!B.parts && !(B.parts = fopen(DIR "parts.pack", "rb"))) { say("parts.pack missing"); return 0; }
    parts_made* o = malloc(sizeof *o); parts_head h; if (!o || !parts_make(B.parts, g_recipe[r].model, g_recipe[r].part, g_recipe[r].n, o) || !body_in(PARTS_FILE, &h, sizeof h, NULL, 0)) { free(o); say("model %d has no parts here", g_recipe[r].model); return 0; }
    const uint8_t* all = K.on ? keep_part(h.tex, h.ntex * sizeof(body_tex)) : NULL;
    const uint32_t was[4] = {B.ntex, B.npiece, B.nset, B.nlist}; int ok = B.nset + 3 <= B.h.nset + MADE_SETS && B.npiece + o->n[0] + o->n[1] + o->n[2] <= B.h.npiece + MADE_PIECES;
    for (int l = 0; ok && l < 3; l++) {
        body_set* s = &B.s[B.nset++]; memset(s, 0, sizeof *s); s->key = key; s->level = l; s->first = B.nlist; s->n = o->n[l]; s->nodes = o->nodes; s->rest = o->rest_at | PARTS_FILE; s->floor = o->floor; s->xmax = o->xmax; s->zmax = o->zmax; s->is_mx = o->is_mx; s->strap = ~0u;
        for (int i = 0; ok && i < o->n[l]; i++) {
            body_piece q = o->piece[l][i]; body_tex t; if (all && q.tex < h.ntex) memcpy(&t, all + q.tex * sizeof t, sizeof t); else { fseek(B.parts, h.tex + q.tex * sizeof t, SEEK_SET); ok = fread(&t, sizeof t, 1, B.parts) == 1; } t.at |= PARTS_FILE;
            uint32_t k = B.h.ntex; while (k < B.ntex && B.t[k].at != t.at) k++; if (k == B.ntex) { if (k >= B.h.ntex + MADE_TEX) ok = 0; else { B.have[k] = 0; B.t[B.ntex++] = t; } }
            q.tex = k; q.shape |= PARTS_FILE; q.bones |= PARTS_FILE; B.l[B.nlist++] = B.npiece; B.p[B.npiece++] = q;
        }
    }
    if (!ok) { B.ntex = was[0]; B.npiece = was[1]; B.nset = was[2]; B.nlist = was[3]; say("no room for model %d", g_recipe[r].model); } free(o); return ok;
}
static int bodies_open(void) {
    if (B.f) return 1; FILE* f = fopen(DIR "bodies.pack", "rb"); if (!f || fread(&B.h, sizeof B.h, 1, f) != 1 || B.h.magic != BODY_MAGIC) { say("bodies.pack missing or of another version"); return 0; }
    const body_head* h = &B.h; B.t = malloc((h->ntex + MADE_TEX) * sizeof *B.t); B.p = malloc((h->npiece + MADE_PIECES) * sizeof *B.p); B.s = malloc((h->nset + MADE_SETS) * sizeof *B.s); B.l = malloc((h->nlist + MADE_PIECES) * 4); B.gx = calloc(h->ntex + MADE_TEX, sizeof *B.gx); B.have = calloc(h->ntex + MADE_TEX, 1); body_made_none();
    #define IN(p, n) (fread(p, 1, n, f) == (size_t)(n))
    if (!IN(B.t, h->ntex * sizeof *B.t) || !IN(B.p, h->npiece * sizeof *B.p) || !IN(B.s, h->nset * sizeof *B.s) || !IN(B.l, h->nlist * 4) || h->nodes > 96) return 0;
    fseek(f, h->rest, SEEK_SET); if (!IN(B.rest, h->nodes * 64) || !IN(B.name, h->nodes * 48) || !IN(B.parent, h->nodes * 4)) return 0; B.f = f; return 1;
}
static const SceGxmTexture* body_picture(uint32_t k, pool* where) {
    if (k >= B.ntex) return NULL; if (B.have[k]) return &B.gx[k]; const pack_tex* t = &B.t[k].t; void* d = gpu(where, t->bytes), *tmp = malloc(t->bytes);
    if (!d || !tmp || !body_in(B.t[k].at, tmp, t->bytes, NULL, 0)) { free(tmp); return NULL; } memcpy(d, tmp, t->bytes); free(tmp);
    if (sceGxmTextureInitSwizzled(&B.gx[k], d, t->dxt5 ? SCE_GXM_TEXTURE_FORMAT_UBC3_ABGR : SCE_GXM_TEXTURE_FORMAT_UBC1_ABGR, t->w, t->h, t->levels) < 0) return NULL;
    sceGxmTextureSetUAddrMode(&B.gx[k], SCE_GXM_TEXTURE_ADDR_REPEAT); sceGxmTextureSetVAddrMode(&B.gx[k], SCE_GXM_TEXTURE_ADDR_REPEAT);
    sceGxmTextureSetMinFilter(&B.gx[k], SCE_GXM_TEXTURE_FILTER_LINEAR); sceGxmTextureSetMagFilter(&B.gx[k], SCE_GXM_TEXTURE_FILTER_LINEAR); sceGxmTextureSetMipFilter(&B.gx[k], SCE_GXM_TEXTURE_MIP_FILTER_ENABLED);
    B.have[k] = 1; return &B.gx[k];
}
static const body_set* body_find(uint32_t key, int rider, int level) { for (int made = 0; made < 2; made++) { for (uint32_t i = 0; i < B.nset; i++) if (B.s[i].key == key && B.s[i].rider == rider && B.s[i].level == level) return &B.s[i]; if (rider || !body_make(key)) break; } return NULL; }
static int on_limb(int i) { for (int n = 0; i >= 0 && i < 96 && n < 96; n++, i = B.parent[i]) if (strstr(B.name[i], "ArmB") || strstr(B.name[i], "LegA")) return 1; return 0; }
/* the triangles of the arms (from the elbow) and legs to the front: a first person camera that stands further back shows only those of the rider */
static void limbs_first(piece* p, uint16_t* i) {
    const uint32_t n = p->d.ni; p->limbs = n; if (!p->d.rider) return; if (p->d.nbones == 1) { p->limbs = on_limb(p->node[0]) ? n : 0; return; }
    uint16_t* t = malloc(n * 2); if (!t) return; memcpy(t, i, n * 2); uint32_t at = 0; int limb[72]; for (uint32_t j = 0; j < p->d.nbones; j++) limb[j] = on_limb(p->node[j]);
    for (int pass = 0; pass < 2; pass++) { for (uint32_t k = 0; k + 2 < n; k += 3) { int in = 1; for (int c = 0; c < 3; c++) { const pack_skin* v = &p->v[t[k + c]]; int sum = 0; for (int w = 0; w < 4; w++) if (v->weight[w] && limb[v->bone[w]]) sum += v->weight[w]; in &= sum > 127; } if (in == pass) continue; memcpy(i + at, t + k, 6), at += 3; } if (!pass) p->limbs = at; }
    free(t);
}
static int body_piece_in(body* b, uint32_t k, uint32_t tex, pool* where) {
    piece* p = &b->p[b->n]; memset(p, 0, sizeof *p); p->d = B.p[k]; if (!(p->tex = body_picture(tex != ~0u ? tex : p->d.tex, where))) return 0;
    const uint32_t nb = p->d.nbones, ni = (p->d.ni + (p->d.ni & 1)) * 2; uint16_t* i = gpu(where, ni); p->node = malloc(nb * 4); p->local = malloc(nb * 64); p->v = malloc(p->d.nv * sizeof *p->v); b->n++;
    if (!i || !p->node || !p->local || !p->v || !body_in(p->d.shape, p->v, p->d.nv * sizeof *p->v, i, ni) || !body_in(p->d.bones, p->node, nb * 4, p->local, nb * 64)) return 0;
    p->i = i; limbs_first(p, i); if (nb != 1) { p->first = b->skins; b->skins += p->d.nv; return 1; }
    p->first = b->stills; b->stills += (p->d.nv + 7) & ~7u; p->still = gpu(where, p->d.nv * sizeof *p->still); p->n = calloc((p->d.nv + 7) & ~7u, 4); if (!p->still || !p->n) return 0;
    for (uint32_t j = 0; j < p->d.nv; j++) {
        const pack_skin* v = &p->v[j]; const float l = 127 / (sqrtf(v->n[0] * v->n[0] + v->n[1] * v->n[1] + v->n[2] * v->n[2]) + 1e-6f);
        const pack_vert o = {{v->p[0], v->p[1], v->p[2]}, {v->uv[0], v->uv[1]}, 0xff808080}; p->still[j] = o; for (int c = 0; c < 3; c++) p->n[j * 4 + c] = (int8_t)lrintf(v->n[c] * l);
    }
    free(p->v); p->v = NULL; return 1;
}
static void body_free(body* b) { for (int k = 0; k < b->n; k++) { free(b->p[k].node); free(b->p[k].local); free(b->p[k].v); free(b->p[k].n); } free(b->p); memset(b, 0, sizeof *b); }
/* what sits on the rider's head alone (helmet, goggles, the head itself): not in the first-person picture, as in the original */
static int on_head(const piece* p) {
    if (!p->d.rider) return 0; for (uint32_t j = 0; j < p->d.nbones; j++) { int i = p->node[j], n = 0; while (i >= 0 && i < 96 && n++ < 96 && !strstr(B.name[i], "Head")) i = B.parent[i]; if (i < 0 || i >= 96 || n >= 96) return 0; } return 1;
}
static int g_headless; /* 1 without the head, 2 only arms and legs */
static int body_load(body* b, const body_choice* c, int level, pool* where) {
    memset(b, 0, sizeof *b); if (!bodies_open()) return 0; b->p = malloc(160 * sizeof *b->p); b->rider_floor = 1e9f;
    const body_set* s = b->bike = c->vehicle ? body_find(c->vehicle, 0, level) : NULL; if (c->vehicle && !s) say("no pictures for vehicle %08x", (unsigned)c->vehicle);
    for (uint32_t k = 0; s && k < s->n && b->n < 160; k++) if (!body_piece_in(b, B.l[s->first + k], ~0u, where)) return 0;
    uint32_t strap = ~0u; if (c->goggles) { const body_set* q = body_find(c->goggles, 1, level); if (q) strap = q->strap; }
    for (uint32_t g = 0; g < c->ngear; g++) {
        s = body_find(c->gear[g], 1, level); if (!s) { say("no pictures for gear %u", (unsigned)(c->gear[g] >> 16)); continue; }
        const int helmet = c->gear[g] == c->helmet && s->strap < s->n; if (s->floor < b->rider_floor) b->rider_floor = s->floor;
        for (uint32_t k = 0; k < s->n && b->n < 160; k++) if (!body_piece_in(b, B.l[s->first + k], helmet && k == s->strap ? strap : ~0u, where)) return 0;
    }
    for (int k = 0; k < b->n; k++) b->p[k].head = on_head(&b->p[k]);
    for (int k = 0; k < 3; k++) if (!(b->out[k] = gpu(where, b->skins * sizeof(pack_vert) + 64)) || !(b->lit[k] = gpu(where, b->stills * 4 + 64))) return 0;
    return b->n;
}
/* the graphics memory body_load will take for the two simpler models, with the pictures that are not here yet (a little more where a helmet's strap has another) */
static uint32_t body_need(const body_choice* c) {
    static uint32_t seen[160]; int n = 0; uint32_t all = 0; if (!bodies_open()) return 0;
    for (int level = 1; level < 3; level++) { uint32_t skins = 0, stills = 0;
        for (int g = -1; g <= (int)c->ngear; g++) { const uint32_t key = g < 0 ? c->vehicle : g < (int)c->ngear ? c->gear[g] : c->goggles; const body_set* s = key ? body_find(key, g >= 0, level) : NULL; if (!s) continue; const int strap = g == (int)c->ngear;
            for (uint32_t k = 0; k < (strap ? 1 : s->n); k++) { const body_piece* p = &B.p[B.l[s->first + k]]; const uint32_t t = strap ? s->strap : p->tex; int i = 0; while (i < n && seen[i] != t) i++;
                if (t < B.ntex && !B.have[t] && i == n) { all += (B.t[t].t.bytes + 63) & ~63u; if (n < 160) seen[n++] = t; } if (strap) break;
                all += (((p->ni + (p->ni & 1)) * 2) + 63) & ~63u; if (p->nbones != 1) skins += p->nv; else stills += (p->nv + 7) & ~7u, all += (p->nv * sizeof(pack_vert) + 63) & ~63u; } }
        all += 3 * (skins * sizeof(pack_vert) + stills * 4 + 256); }
    return all;
}
/* ---- the menus' reader: everything body_load will ask for, in the order it lies on the card, neighbours in one go ---- */
typedef struct { uint32_t at, n; } wanted; static wanted g_wanted[640]; static int g_nwanted;
static void want(uint32_t at, uint32_t n) { for (int i = 0; i < g_nwanted; i++) if (g_wanted[i].at == at && g_wanted[i].n == n) return; if (!keep_find(at, n) && g_nwanted < 640) g_wanted[g_nwanted++] = (wanted){at, n}; }
static void want_picture(uint32_t k) { if (k < B.ntex) want(B.t[k].at, B.t[k].t.bytes); }
static void want_piece(uint32_t k) { const body_piece* p = &B.p[k]; want_picture(p->tex); want(p->shape, p->nv * sizeof(pack_skin) + (p->ni + (p->ni & 1)) * 2); want(p->bones, p->nbones * 68); }
static int wanted_order(const void* a, const void* b) { const uint32_t x = ((const wanted*)a)->at, y = ((const wanted*)b)->at; return (x > y) - (x < y); }
static uint8_t* g_several;
static void body_want(const body_choice* c) {
    K.clock++; g_nwanted = 0; if (!bodies_open()) return; body_made_none();
    const body_set* s = c->vehicle ? body_find(c->vehicle, 0, 0) : NULL; if (s) { want(s->rest, s->nodes * 64); for (uint32_t k = 0; k < s->n; k++) want_piece(B.l[s->first + k]); }
    if (c->goggles && (s = body_find(c->goggles, 1, 0)) && s->strap != ~0u) want_picture(s->strap);
    for (uint32_t g = 0; g < c->ngear; g++) if ((s = body_find(c->gear[g], 1, 0))) for (uint32_t k = 0; k < s->n; k++) want_piece(B.l[s->first + k]);
    qsort(g_wanted, g_nwanted, sizeof *g_wanted, wanted_order); uint8_t* several = g_several; const uint32_t room = 256 << 10; if (!several) g_several = several = malloc(room);
    for (int i = 0, j; i < g_nwanted; i = j) {
        const uint32_t from = g_wanted[i].at; uint32_t to = from + g_wanted[i].n; for (j = i + 1; several && j < g_nwanted && g_wanted[j].at <= to + 8192 && g_wanted[j].at + g_wanted[j].n - from <= room; j++) if (g_wanted[j].at + g_wanted[j].n > to) to = g_wanted[j].at + g_wanted[j].n;
        if (j == i + 1 || !keep_read(from, to - from, several)) { for (int k = i; k < j; k++) keep_get(g_wanted[k].at, g_wanted[k].n); continue; }
        for (int k = i; k < j; k++) { uint8_t* d = keep_room(g_wanted[k].at, g_wanted[k].n); if (d) memcpy(d, several + (g_wanted[k].at - from), g_wanted[k].n); }
    }
}
static int body_reader(SceSize n, void* p) { (void)n; (void)p; for (;;) { sceKernelWaitSema(K.go, 1, NULL); if (K.quit) break; body_want(&K.now); __atomic_store_n(&K.state, 2, __ATOMIC_RELEASE); } return 0; }
static void keep_open(void) {
    static int tried; if (tried) return; tried = 1; K.file[0] = sceIoOpen(DIR "bodies.pack", SCE_O_RDONLY, 0); K.file[1] = sceIoOpen(DIR "parts.pack", SCE_O_RDONLY, 0); if (K.file[0] < 0 || K.file[1] < 0) return;
    K.go = sceKernelCreateSema("bodies", 0, 0, 1, NULL); const SceUID t = sceKernelCreateThread("bodies", body_reader, 0x10000100 + 10, 0x10000, 0, SCE_KERNEL_CPU_MASK_USER_1, NULL); if (K.go < 0 || t < 0) return; K.thread = t; soft_too(t); K.on = 1; parts_kept = keep_part; if (sceKernelStartThread(t, 0, NULL) < 0) K.on = 0, parts_kept = NULL;
}
/* light on a rigid piece: its normals against the lamp turned into the piece's own space, 8 at a time */
static void light_still(const piece* p, const float m[16], uint32_t* out) {
    float l[3], n = 1e-6f; for (int c = 0; c < 3; c++) { l[c] = m[c * 4] * g_lamp[0] + m[c * 4 + 1] * g_lamp[1] + m[c * 4 + 2] * g_lamp[2]; n += m[c] * m[c]; }
    n = 1 / sqrtf(n); for (int c = 0; c < 3; c++) l[c] *= n; /* the bones may be scaled */
    const float size = sqrtf(l[0] * l[0] + l[1] * l[1] + l[2] * l[2]) + 1e-6f, g = g_gain * 128, k = size * g * 65536 / 2 / (127 * 127);
    const int8x8_t lx = vdup_n_s8(lrintf(l[0] / size * 127)), ly = vdup_n_s8(lrintf(l[1] / size * 127)), lz = vdup_n_s8(lrintf(l[2] / size * 127));
    const int16_t kk = k > 32767 ? 32767 : (int16_t)k; const int16x8_t base = vdupq_n_s16((int16_t)(g_lamp[3] * g)), zero = vdupq_n_s16(0);
    const int8_t* s = p->n;
    for (uint32_t i = 0; i < p->d.nv; i += 8, s += 32, out += 8) {
        const int8x8x4_t v = vld4_s8(s); int16x8_t d = vmull_s8(v.val[0], lx); d = vqaddq_s16(vmlal_s8(d, v.val[1], ly), vmull_s8(v.val[2], lz));
        const uint8x8_t u = vqmovun_s16(vqaddq_s16(base, vqdmulhq_n_s16(vmaxq_s16(d, zero), kk)));
        const uint8x8x4_t o = {{u, u, u, vdup_n_u8(255)}}; vst4_u8((uint8_t*)out, o);
    }
}
static void body_draw(const body* b, const float (*bike)[16], int nb, const float (*rider)[16], int nr, const float vp[16]) {
    pack_vert* out = b->out[g_frame % 3]; uint32_t* lit = b->lit[g_frame % 3]; const float g = g_gain * 128; static float at[160][16];
    const float32x4_t lamp = {g_lamp[0], g_lamp[1], g_lamp[2], 0};
    for (int k = 0; k < b->n; k++) {
        const piece* p = &b->p[k]; const float (*pose)[16] = p->d.rider ? rider : bike; const int n = p->d.rider ? nr : nb; if (!n || (p->head && g_headless) || (g_headless == 2 && !p->limbs)) continue;
        static float m[72][16]; for (uint32_t j = 0; j < p->d.nbones; j++) mul(p->local[j], pose[p->node[j] < n ? p->node[j] : 0], m[j]);
        if (p->still) { light_still(p, m[0], lit + p->first); mul(m[0], vp, at[k]); continue; }
        pack_vert* o = out + p->first;
        for (uint32_t i = 0; i < p->d.nv; i++, o++) {
            const pack_skin* v = &p->v[i]; if (!(i & 3)) __builtin_prefetch(v + 8);
            float32x4_t q = vdupq_n_f32(0), w = q;
            for (int j = 0; j < 4 && v->weight[j]; j++) {
                const float* a = m[v->bone[j]]; const float t = v->weight[j] * (1 / 255.0f); const float32x4_t r0 = vld1q_f32(a), r1 = vld1q_f32(a + 4), r2 = vld1q_f32(a + 8);
                float32x4_t c = vmlaq_n_f32(vld1q_f32(a + 12), r0, v->p[0]); c = vmlaq_n_f32(c, r1, v->p[1]); c = vmlaq_n_f32(c, r2, v->p[2]); q = vmlaq_n_f32(q, c, t);
                c = vmulq_n_f32(r0, v->n[0]); c = vmlaq_n_f32(c, r1, v->n[1]); c = vmlaq_n_f32(c, r2, v->n[2]); w = vmlaq_n_f32(w, c, t);
            }
            float32x4_t a = vmulq_f32(w, w), q2 = vmulq_f32(w, lamp);
            const float l2 = vgetq_lane_f32(a, 0) + vgetq_lane_f32(a, 1) + vgetq_lane_f32(a, 2) + 1e-6f, d = vgetq_lane_f32(q2, 0) + vgetq_lane_f32(q2, 1) + vgetq_lane_f32(q2, 2);
            const float s = d > 0 ? d / sqrtf(l2) : 0; float x = (g_lamp[3] + s) * g; if (x > 255) x = 255; const uint32_t u = (uint32_t)x;
            float e[6]; vst1q_f32(e, q); e[3] = v->uv[0]; e[4] = v->uv[1]; ((uint32_t*)e)[5] = 0xff000000u | u << 16 | u << 8 | u; memcpy(o, e, sizeof *o);
        }
    }
    for (int pass = 0; pass < 3; pass++) {
        if (pass == 1) depth(SCE_GXM_DEPTH_FUNC_LESS_EQUAL, 0);
        if (pass < 2) sceGxmSetFragmentProgram(g_ctx, pass ? g_flight : g_fsolid);
        for (int k = 0; k < b->n; k++) {
            const piece* p = &b->p[k]; if (!(p->d.rider ? nr : nb) || (p->head && g_headless) || (g_headless == 2 && !p->limbs) || (pass == 2) != (p->d.cut != 0)) continue;
            if (pass == 2) { const float t[4] = {g_gain * 0.85f, g_gain * 0.85f, g_gain * 0.85f, 1}; tinted(g_fcut, t); }
            const uint32_t ni = g_headless == 2 ? p->limbs : p->d.ni; if (pass != 1) sceGxmSetFragmentTexture(g_ctx, 0, p->tex);
            if (p->still) { g_colours = lit + p->first; draw(pass == 1 ? 2 : 0, at[k], p->still, p->i, ni); }
            else draw(pass == 1, vp, out + p->first, p->i, ni);
        }
    }
    depth(SCE_GXM_DEPTH_FUNC_LESS_EQUAL, 1);
}

