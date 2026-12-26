/* bodies <out> [part of]: bodies.pack (app/pack.h) */
#define BODIES
#include "bake.c"
int body_out(int rider); void body_facts(body_set*, float (*)[16]); int body_skeleton(float (*)[16], char (*)[48], int*); void body_forget(void); int body_gear_type(int);
int all_of(const char*, const char*, int*, int); int model_of_ai(int); int model_of_player(int);
static body_tex* T; static body_piece* P; static body_set* S; static uint32_t* L; static uint8_t** TD; static uint64_t* TH; static unsigned nt, np, ns, nl; static float (*R)[96][16];
static uint64_t hash(const void* d, size_t n, uint64_t h) { const uint8_t* p = d; while (n--) h = (h ^ *p++) * 1099511628211ull; return h; }
unsigned bodies_count(void) { return nl; }
static unsigned known(const uint8_t* d, unsigned n) { const uint64_t h = hash(d, n, 1469598103934665603ull); for (unsigned i = 0; i < nt; i++) if (TH[i] == h && T[i].t.bytes == n) return i;
    T = realloc(T, (nt + 1) * sizeof *T); TD = realloc(TD, (nt + 1) * sizeof *TD); TH = realloc(TH, (nt + 1) * 8); TH[nt] = h; TD[nt] = memcpy(malloc(n), d, n); T[nt].t.bytes = n; T[nt].at = 0; nt++; H.ntex = nt - 1; return ~0u; }
static struct { uint8_t* d; size_t n; uint64_t h; uint32_t at; } *B; static unsigned nb; /* shapes and bones, each once */
static unsigned blob(const void* x, size_t nx, const void* y, size_t ny) {
    const uint64_t h = hash(y, ny, hash(x, nx, 1469598103934665603ull)); for (unsigned i = 0; i < nb; i++) if (B[i].h == h && B[i].n == nx + ny) return i;
    B = realloc(B, (nb + 1) * sizeof *B); B[nb].d = malloc(nx + ny); memcpy(B[nb].d, x, nx); memcpy(B[nb].d + nx, y, ny); B[nb].n = nx + ny; B[nb].h = h; return nb++;
}
/* stands in for bake.c's: a piece once */
static void piece_in(const pack_piece* m, const pack_skin* v, const uint16_t* i) {
    uint16_t* ix = calloc(m->ni + 1, 2); memcpy(ix, i, m->ni * 2); body_piece q; memset(&q, 0, sizeof q);
    q.shape = blob(v, m->nv * sizeof *v, ix, (m->ni + (m->ni & 1)) * 2); q.bones = blob(m->node, m->nbones * 4, m->local, m->nbones * 64); q.tex = m->tex; q.cut = m->cut; q.rider = m->rider; q.nv = m->nv; q.ni = m->ni; q.nbones = m->nbones; free(ix);
    unsigned k = 0; while (k < np && memcmp(&P[k], &q, sizeof q)) k++;
    if (k == np) { P = realloc(P, (np + 1) * sizeof *P); P[np++] = q; }
    L = realloc(L, (nl + 1) * 4); L[nl++] = k;
}
extern float g_at_distance; static int g_level;
static void level(int l) { static const float at[3] = {0, 50, 130}; g_level = l; g_at_distance = at[l]; }
static int find(uint32_t key, int rider) { for (unsigned i = 0; i < ns; i++) if (S[i].key == key && S[i].rider == rider && S[i].level == g_level) return i; return -1; }
static int set(uint32_t key, int rider) {
    S = realloc(S, (ns + 1) * sizeof *S); R = realloc(R, (ns + 1) * sizeof *R); body_set* s = &S[ns]; memset(s, 0, sizeof *s); s->key = key; s->rider = rider; s->level = g_level; s->strap = ~0u; s->first = nl; s->n = body_out(rider); body_facts(s, R[ns]); return ns++;
}
static void vehicle(int model, const int* parts, int n) {
    const uint32_t k = body_vehicle(model, parts, n); if (find(k, 0) >= 0) return; int a, b; models_build(model, parts, n, NULL, 0, &a, &b); if (!a) { printf("vehicle model %d with %d parts: nothing drawn\n", model, n); return; } for (int l = 0; l < 3; l++) level(l), set(k, 0); level(0);
}
static int g_goggles = -1, g_helmet = -1; /* a pair to find straps with */
static int item(int gear, int skin) {
    const uint32_t k = body_gear(gear, skin); int f = find(k, 1); if (f >= 0) return f;
    const int type = body_gear_type(gear); int g[3] = {gear, skin, -1}, a, b, n = skin >= 0 ? 2 : 1; models_build(-1, NULL, 0, g, n, &a, &b); f = set(k, 1);
    if (type != 1 && type != 2) return f; /* helmets and goggles: which piece is the strap, and its picture with these goggles */
    int helmet = type == 1 ? gear : g_helmet; const int goggles = type == 2 ? gear : g_goggles; unsigned was = nl;
    int one_[2] = {helmet, skin}, two[3] = {helmet, goggles, skin}; const unsigned c = nl; models_build(-1, NULL, 0, one_, n, &a, &b); const unsigned na = body_out(1); models_build(-1, NULL, 0, two, n + 1, &a, &b); body_out(1);
    for (unsigned i = 0; i < na; i++) if (L[c + i] != L[c + na + i]) S[f].strap = type == 1 ? i : P[L[c + na + i]].tex;
    nl = was; return f;
}
static int outfit(const int* gear, int n) { /* its items one by one, checked against the whole outfit built at once */
    static const int order[] = {3, 1, 2, 4, 9, 11}; int skin = -1, a, b; for (int i = 0; i < n; i++) if (body_gear_type(gear[i]) == 10) skin = gear[i];
    body_piece got[256]; unsigned ng = 0; int strap = -1; for (int o = 0; o < 6; o++) for (int i = 0; i < n; i++) if (body_gear_type(gear[i]) == order[o]) { const int s = item(gear[i], skin); if (o == 1 && S[s].strap != ~0u) strap = ng + S[s].strap; if (o == 2 && strap >= 0 && S[s].strap != ~0u) got[strap].tex = S[s].strap; for (unsigned k = 0; k < S[s].n; k++) got[ng++] = P[L[S[s].first + k]]; }
    models_build(-1, NULL, 0, gear, n, &a, &b); const unsigned was = nl; body_out(1); int bad = nl - was != ng; for (unsigned k = 0; k < ng && !bad; k++) bad = memcmp(&P[L[was + k]], &got[k], sizeof *got); nl = was; return bad;
}
int main(int c, char** v) {
    settings_load("/nonexistent"); g_settings.model_lod = 1; CAP = 512; g_pixels_known = known; if (!models_open(DATA_DIR "/game")) return 1; g_ft = tmpfile(); static int id[4096]; int parts[64], n, bad = 0, sets;
    n = all_of("AIVehicle", "AIVehicleId", id, 4096); for (int i = 0; i < n; i++) { const int m = events_vehicle_parts(0, id[i], parts, 64); vehicle(model_of_ai(id[i]), parts, m); if (i % 8 == 7) body_forget(); }
    printf("%d AI vehicles: %u sets, %u pictures, %u pieces\n", n, ns, nt, np); fflush(stdout);
    n = all_of("PlayerVehicle", "PlayerVehicleId", id, 4096); for (int i = 0; i < n; i++) vehicle(model_of_player(id[i]), parts, events_vehicle_parts(-1, id[i], parts, 64));
    n = all_of("VehicleModel", "VehicleModelId", id, 4096); for (int i = 0; i < n; i++) { const int m = events_model_parts(id[i], parts, 64); if (m) vehicle(id[i], parts, m); if (i % 8 == 7) body_forget(); }
    printf("and %d models: %u sets, %u pictures, %u pieces\n", n, ns, nt, np); fflush(stdout); const unsigned nv = ns;
    int gear[64]; { const int m = events_rider_gear(-1, 0, gear, 64); for (int i = 0; i < m; i++) { if (body_gear_type(gear[i]) == 1) g_helmet = gear[i]; if (body_gear_type(gear[i]) == 2) g_goggles = gear[i]; } } sets = all_of("RiderGearSetGear", "RiderGearSetId", id, 4096); for (int i = 0; i < sets; i++) { const int m = events_rider_gear(0, id[i], gear, 64); for (int l = 0; l < 3; l++) level(l), bad += outfit(gear, m); level(0); if (i % 8 == 7) body_forget(); }
    const int m = events_rider_gear(-1, 0, gear, 64); for (int l = 0; l < 3; l++) level(l), bad += outfit(gear, m); level(0); int skin = -1; for (int i = 0; i < m; i++) if (body_gear_type(gear[i]) == 10) skin = gear[i];
    n = all_of("RiderGear", "RiderGearId", id, 4096); for (int i = 0; i < n; i++) if (body_gear_type(id[i]) != 10) { for (int l = 0; l < 3; l++) level(l), item(id[i], skin); level(0); if (i % 16 == 15) body_forget(); }
    printf("%d outfits (%d not the same as built at once), %d gear: %u sets\n", 3 * (sets + 1), bad, n, ns - nv);
    body_head h = {BODY_MAGIC, nt, np, ns, nl}; static float rest[96][16]; static char name[96][48]; static int parent[96]; { int a, b; models_build(-1, NULL, 0, gear, m, &a, &b); } h.nodes = body_skeleton(rest, name, parent);
    /* pack_pixels left each picture's description in g_ft, in order */
    rewind(g_ft); for (unsigned i = 0; i < nt; i++) { if (fread(&T[i].t, sizeof T[i].t, 1, g_ft) != 1) return printf("pictures lost\n"), 1; fseek(g_ft, T[i].t.bytes, SEEK_CUR); }
    uint32_t at = sizeof h + nt * sizeof *T + np * sizeof *P + ns * sizeof *S + nl * 4; h.rest = at; at += h.nodes * 64; h.names = at; at += h.nodes * 52;
    for (unsigned i = 0; i < ns; i++) { S[i].rest = at; at += S[i].nodes * 64; }
    long tb = 0; for (unsigned i = 0; i < nt; i++) T[i].at = at, at += T[i].t.bytes, tb += T[i].t.bytes; for (unsigned i = 0; i < nb; i++) B[i].at = at, at += B[i].n; for (unsigned i = 0; i < np; i++) P[i].shape = B[P[i].shape].at, P[i].bones = B[P[i].bones].at;
    FILE* f = fopen(v[1], "wb"); fwrite(&h, sizeof h, 1, f); fwrite(T, sizeof *T, nt, f); fwrite(P, sizeof *P, np, f); fwrite(S, sizeof *S, ns, f); fwrite(L, 4, nl, f);
    fwrite(rest, 64, h.nodes, f); fwrite(name, 48, h.nodes, f); fwrite(parent, 4, h.nodes, f); for (unsigned i = 0; i < ns; i++) fwrite(R[i], 64, S[i].nodes, f);
    for (unsigned i = 0; i < nt; i++) fwrite(TD[i], 1, T[i].t.bytes, f); for (unsigned i = 0; i < nb; i++) fwrite(B[i].d, 1, B[i].n, f);
    if (ftell(f) != at) printf("sizes do not add up: %ld %u\n", ftell(f), at); fclose(f); printf("%s: %.1f MB, pictures %.1f\n", v[1], at / 1048576.0, tb / 1048576.0); return 0;
}
