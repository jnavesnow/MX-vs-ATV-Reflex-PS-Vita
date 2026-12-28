/* parts <out>: parts.pack (app/parts.h), then checked: bikes with parts picked at random, put together from the pack and built at once by the viewer's loader */
#define BODIES
#include "bake.c"
#include "../app/parts.h"
int parts_of(int, int*, int*, int); int all_of(const char*, const char*, int*, int); int x_nbike(void); int x_surface(int, int, pack_piece*, const pack_skin**, const uint16_t**, char*, float*, float*, float*); void x_facts(int*, int*, float (*)[16]);
int x_material(const char*, const char*, int, int (*)(const char*), char*, unsigned*, unsigned*); void body_forget(void); int body_out(int);
static void piece_in(const pack_piece* m, const pack_skin* v, const uint16_t* i); static body_piece g_got[768]; static int g_ngot;
unsigned bodies_count(void) { return g_ngot; }
static uint64_t hash(const void* d, size_t n, uint64_t h) { const uint8_t* p = d; while (n--) h = (h ^ *p++) * 1099511628211ull; return h; }
static body_tex* T; static uint8_t** TD; static uint64_t* TH; static unsigned nt;
static unsigned known(const uint8_t* d, unsigned n) { const uint64_t h = hash(d, n, 1469598103934665603ull); for (unsigned i = 0; i < nt; i++) if (TH[i] == h && T[i].t.bytes == n) return i;
    T = realloc(T, (nt + 1) * sizeof *T); TD = realloc(TD, (nt + 1) * sizeof *TD); TH = realloc(TH, (nt + 1) * 8); TH[nt] = h; TD[nt] = memcpy(malloc(n), d, n); T[nt].t.bytes = n; T[nt].at = 0; nt++; H.ntex = nt - 1; return ~0u; }
static struct { uint8_t* d; size_t n; uint64_t h; uint32_t at; } *B; static unsigned nb;
static unsigned blob(const void* x, size_t nx, const void* y, size_t ny) {
    const uint64_t h = hash(y, ny, hash(x, nx, 1469598103934665603ull)); for (unsigned i = 0; i < nb; i++) if (B[i].h == h && B[i].n == nx + ny) return i;
    B = realloc(B, (nb + 1) * sizeof *B); B[nb].d = malloc(nx + ny); memcpy(B[nb].d, x, nx); memcpy(B[nb].d + nx, y, ny); B[nb].n = nx + ny; B[nb].h = h; return nb++;
}
static body_piece shape(const pack_piece* m, const pack_skin* v, const uint16_t* i) {
    uint16_t* ix = calloc(m->ni + 1, 2); memcpy(ix, i, m->ni * 2); body_piece q; memset(&q, 0, sizeof q); q.shape = blob(v, m->nv * sizeof *v, ix, (m->ni + (m->ni & 1)) * 2); q.bones = blob(m->node, m->nbones * 4, m->local, m->nbones * 64);
    q.nv = m->nv; q.ni = m->ni; q.nbones = m->nbones; free(ix); return q;
}
static void piece_in(const pack_piece* m, const pack_skin* v, const uint16_t* i) { body_piece q = shape(m, v, i); q.tex = m->tex; q.cut = m->cut; q.rider = 0; g_got[g_ngot++] = q; }
/* could a surface of this model ask for it: the names are cut a word at a time down to two */
static parts_piece* S; static int nS;
static int wanted(const char* material) {
    const char* m = parts_plain(material); for (int i = 0; i < nS; i++) { char b[64]; snprintf(b, sizeof b, "%s", parts_plain(S[i].binding)); for (;;) { const size_t l = strlen(b); if (!strncasecmp(m, b, l) && (!m[l] || m[l] == '_')) return 1; int w = 1; for (char* c = b; *c; c++) w += *c == '_'; char* u = strrchr(b, '_'); if (!u || w <= 2) break; *u = 0; } } return 0;
}
static parts_mat* M; static int nM; static struct { char key[160]; int first, n; } K[2048]; static int nK;
static void mats(const char* db, const char* pkg, uint32_t* first, uint32_t* n) {
    char key[160]; snprintf(key, sizeof key, "%s/%s", db, pkg); for (int i = 0; i < nK; i++) if (!strcmp(K[i].key, key)) { *first = K[i].first; *n = K[i].n; return; }
    *first = nM; char name[48]; unsigned t, c; for (int k = 0; db[0] && x_material(db, pkg, k, wanted, name, &t, &c); k++) { M = realloc(M, (nM + 1) * sizeof *M); memset(&M[nM], 0, sizeof *M); strcpy(M[nM].name, name); M[nM].tex = t; M[nM++].cut = c; }
    *n = nM - *first; strcpy(K[nK].key, key); K[nK].first = *first; K[nK++].n = *n;
}
static void surfaces(int from, parts_part* p) { /* of what models_build has just made, those after `from` */
    p->first = nS; for (int i = from; i < x_nbike(); i++) for (int l = 0; l < 3; l++) { pack_piece m; const pack_skin* v; const uint16_t* ix; char b[96]; parts_piece q; memset(&q, 0, sizeof q); if (!x_surface(i, l, &m, &v, &ix, b, &q.floor, &q.xmax, &q.zmax)) continue;
        if (l) q.floor = 1e9f, q.xmax = q.zmax = -1e9f; if (strlen(b) > 47) printf("long binding %s\n", b); snprintf(q.binding, 48, "%s", b); q.level = l; q.d = shape(&m, v, ix); S = realloc(S, (nS + 1) * sizeof *S); S[nS++] = q; } p->n = nS - p->first;
}
extern float g_at_distance;
int main(int c, char** v) {
    settings_load("/nonexistent"); g_settings.model_lod = 1; CAP = 512; g_pixels_known = known; if (!models_open(DATA_DIR "/game")) return 1; g_ft = tmpfile();
    static int id[4096], part[2048], type[2048]; const int nv = all_of("VehicleModel", "VehicleModelId", id, 4096); static parts_model PM[256]; static uint8_t* PD[256]; int nm = 0, a, b;
    for (int i = 0; i < nv; i++) {
        const int np = parts_of(id[i], part, type, 2048); int kit = -1, sold = 0; for (int k = 0; k < np; k++) { if (type[k] == 11 && kit < 0) kit = k; sold += type[k] != 11; } if (kit < 0 || np < 12) continue;
        nS = nM = nK = 0; parts_block h; memset(&h, 0, sizeof h); static parts_part P[2048]; memset(P, 0, sizeof P); int nodes, mx; char chassis[160] = "";
        models_build(id[i], &part[kit], 1, NULL, 0, &a, &b); const int body = x_nbike(); /* the chassis alone */
        for (int k = 0; k < np; k++) { P[k].id = part[k]; P[k].type = type[k]; const int one[2] = {type[k] == 11 ? part[k] : part[kit], part[k]}; gar_item it; if (!events_part(part[k], &it)) continue;
            if (type[k] == 11) { char key[160]; snprintf(key, sizeof key, "%s/%s", it.model_db, it.model_pkg); if (!chassis[0]) strcpy(chassis, key); else if (strcmp(chassis, key)) printf("model %d: kit %d has another chassis %s, not %s\n", id[i], part[k], key, chassis); }
            models_build(id[i], one, type[k] == 11 ? 1 : 2, NULL, 0, &a, &b); surfaces(type[k] == 11 ? 0 : body, &P[k]); }
        for (int k = 0; k < np; k++) { gar_item it; if (!events_part(part[k], &it)) continue; mats(it.mat_db, it.mat_pkg, &P[k].mat, &P[k].nmat); mats(it.model_db, it.model_pkg, &P[k].own, &P[k].nown); }
        x_facts(&nodes, &mx, h.rest); h.nodes = nodes; h.is_mx = mx; h.npart = np; h.npiece = nS; h.nmat = nM; const size_t z = sizeof h + np * sizeof *P + nS * sizeof *S + nM * sizeof *M; uint8_t* d = malloc(z), *q = d;
        memcpy(q, &h, sizeof h); q += sizeof h; memcpy(q, P, np * sizeof *P); q += np * sizeof *P; memcpy(q, S, nS * sizeof *S); q += nS * sizeof *S; memcpy(q, M, nM * sizeof *M); PD[nm] = d; PM[nm].model = id[i]; PM[nm++].bytes = z;
        printf("model %d: %d parts, %d surfaces, %d materials, %zu KB; %u pictures, %u shapes so far\n", id[i], np, nS, nM, z >> 10, nt, nb); fflush(stdout); body_forget();
    }
    rewind(g_ft); long tb = 0; for (unsigned i = 0; i < nt; i++) { if (fread(&T[i].t, sizeof T[i].t, 1, g_ft) != 1) return printf("pictures lost\n"), 1; fseek(g_ft, T[i].t.bytes, SEEK_CUR); } fseek(g_ft, 0, SEEK_END);
    parts_head h = {PARTS_MAGIC, nm, nt, 0}; uint32_t at = sizeof h + nm * sizeof *PM; for (int i = 0; i < nm; i++) PM[i].at = at, at += PM[i].bytes; h.tex = at; at += nt * sizeof *T; for (unsigned i = 0; i < nt; i++) T[i].at = at, at += T[i].t.bytes, tb += T[i].t.bytes; const unsigned shapes = nb; for (unsigned i = 0; i < nb; i++) B[i].at = at, at += B[i].n;
    FILE* f = fopen(v[1], "wb"); fwrite(&h, sizeof h, 1, f); fwrite(PM, sizeof *PM, nm, f); for (int i = 0; i < nm; i++) { const parts_block* k = (void*)PD[i]; parts_piece* q = (void*)(PD[i] + sizeof *k + k->npart * sizeof(parts_part)); for (uint32_t j = 0; j < k->npiece; j++) q[j].d.shape = B[q[j].d.shape].at, q[j].d.bones = B[q[j].d.bones].at; fwrite(PD[i], 1, PM[i].bytes, f); }
    fwrite(T, sizeof *T, nt, f); for (unsigned i = 0; i < nt; i++) fwrite(TD[i], 1, T[i].t.bytes, f); for (unsigned i = 0; i < nb; i++) fwrite(B[i].d, 1, B[i].n, f); if (ftell(f) != at) printf("sizes do not add up\n"); fclose(f); printf("%s: %.1f MB, pictures %.1f\n", v[1], at / 1048576.0, tb / 1048576.0);
    if (!getenv("BAKE_CHECK")) return 0; /* the check, for whoever changes this: BAKE_CHECK=1 */
    f = fopen(v[1], "rb"); srand(7); int bad = 0, done = 0; const unsigned pictures = nt; static parts_made o;
    for (int t = 0; t < 400; t++) { const int model = PM[t % nm].model, np = parts_of(model, part, type, 2048); int pick[32], n = 0; for (int ty = 0; ty < 32; ty++) { int have[2048], k = 0; for (int i = 0; i < np; i++) if (type[i] == ty) have[k++] = part[i]; if (k && n < 32) pick[n++] = have[rand() % k]; }
        if (!parts_make(f, model, pick, n, &o)) { printf("model %d not made\n", model); bad++; continue; } models_build(model, pick, n, NULL, 0, &a, &b); int wrong = 0;
        for (int l = 0; l < 3; l++) { static const float dist[3] = {0, 50, 130}; g_at_distance = dist[l]; g_ngot = 0; body_out(0); if (g_ngot != o.n[l]) { wrong++; if (bad < 8) printf("model %d level %d: %d pieces, not %d\n", model, l, o.n[l], g_ngot); continue; }
            for (int i = 0; i < g_ngot; i++) { body_piece q = g_got[i], w = o.piece[l][i]; if (q.shape >= shapes || q.bones >= nb || B[q.shape].at != w.shape || B[q.bones].at != w.bones || q.tex != w.tex || q.cut != w.cut || q.nv != w.nv || q.ni != w.ni) { wrong++; if (bad < 8) printf("model %d level %d piece %d: tex %u, not %u; cut %u %u\n", model, l, i, w.tex, q.tex, w.cut, q.cut); } } }
        bad += wrong > 0; done++; if (t % 24 == 23) body_forget(); }
    printf("%d bikes with parts at random: %d not as built at once; %u new pictures\n", done, bad, nt - pictures); return bad > 0;
}
