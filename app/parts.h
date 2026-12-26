/* parts.pack: every part the garage sells, for the bikes and ATVs. A vehicle with its own choice of parts is put together from it by
 * the original's rule for which part's material a surface wears (ReflexVehicleMaterials.cs; models.c material_of). parts_head;
 * nmodel x parts_model; at each model's `at`: parts_block, its lists; then the pictures and shapes. Used on the Mac by the baker to
 * check itself (bake/parts.c) and on the Vita by body.inc */
#pragma once
#include "pack.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#define PARTS_MAGIC 0x31505352u /* RSP1 */
#define PARTS_FILE 0x80000000u  /* in a place in the file: of parts.pack, not bodies.pack */
typedef struct { uint32_t magic, nmodel, ntex, tex; } parts_head; /* tex: where ntex x body_tex are */
typedef struct { int32_t model; uint32_t at, bytes; } parts_model;
typedef struct { uint32_t nodes, npart, npiece, nmat, is_mx; float rest[96][16]; } parts_block;
typedef struct { int32_t id, type; uint32_t first, n, mat, nmat, own, nown; } parts_part; /* its surfaces; the materials it chooses, and those of its own model */
typedef struct { body_piece d; uint32_t level; float floor, xmax, zmax; char binding[48]; } parts_piece;
typedef struct { char name[48]; uint32_t tex, cut; } parts_mat; /* tex ~0: no picture, the surface is left out */
#define PARTS_MOST 160
typedef struct { body_piece piece[3][PARTS_MOST]; int n[3]; float floor, xmax, zmax; uint32_t nodes, is_mx, rest_at; float rest[96][16]; } parts_made;

typedef struct { const parts_mat* m; uint32_t n; int chosen; } parts_source;
static const char* parts_plain(const char* s) { return strncasecmp(s, "HR_", 3) ? s : s + 3; }
static const parts_mat* parts_material(const char* binding, const parts_source* src, int nsrc) {
    char name[64]; snprintf(name, sizeof name, "%s", parts_plain(binding));
    for (;;) {
        const parts_mat* best = NULL; size_t best_len = 0; const size_t len = strlen(name); int best_chosen = 0;
        for (int s = 0; s < nsrc; s++) for (uint32_t i = 0; i < src[s].n; i++) {
            const char* n = parts_plain(src[s].m[i].name); if (strncasecmp(n, name, len) || (n[len] && n[len] != '_')) continue; const size_t l = strlen(n);
            if (!best || l > best_len || (l == best_len && src[s].chosen && !best_chosen)) { best = &src[s].m[i]; best_len = l; best_chosen = src[s].chosen; }
        }
        if (best) return best;
        int words = 1; for (const char* c = name; *c; c++) words += *c == '_'; char* u = strrchr(name, '_'); if (!u || words <= 2) return NULL; *u = 0;
    }
}
static const uint8_t* (*parts_kept)(uint32_t at, uint32_t n); /* the menus' own way to the file's bytes (body.inc); NULL: read them */
/* the order is models.c's: the chassis, a dirt bike's tyres, the other parts */
static int parts_make(FILE* f, int model, const int* ids, int n, parts_made* o) {
    parts_head h; parts_model m; memset(o, 0, sizeof *o); uint8_t* d; uint32_t i = 0;
    if (parts_kept) {
        const uint8_t* k = parts_kept(0, sizeof h); if (!k) return 0; memcpy(&h, k, sizeof h); if (h.magic != PARTS_MAGIC || !(k = parts_kept(sizeof h, h.nmodel * sizeof m))) return 0;
        for (; i < h.nmodel; i++) { memcpy(&m, k + i * sizeof m, sizeof m); if (m.model == model) break; } if (i == h.nmodel || !(k = parts_kept(m.at, m.bytes)) || !(d = malloc(m.bytes))) return 0; memcpy(d, k, m.bytes);
    } else {
        if (!f || fseek(f, 0, SEEK_SET) || fread(&h, sizeof h, 1, f) != 1 || h.magic != PARTS_MAGIC) return 0;
        for (; i < h.nmodel; i++) if (fread(&m, sizeof m, 1, f) != 1 || m.model == model) break; if (i == h.nmodel || m.model != model) return 0;
        d = malloc(m.bytes); if (!d || fseek(f, m.at, SEEK_SET) || fread(d, 1, m.bytes, f) != m.bytes) { free(d); return 0; }
    }
    const parts_block* b = (const parts_block*)d; const parts_part* P = (const parts_part*)(b + 1); const parts_piece* S = (const parts_piece*)(P + b->npart); const parts_mat* M = (const parts_mat*)(S + b->npiece);
    const parts_part *kit = NULL, *tyre = NULL, *part[32]; int np = 0;
    for (int k = 0; k < n; k++) for (i = 0; i < b->npart; i++) if (P[i].id == ids[k]) { if (P[i].type == 11) kit = &P[i]; else if (np < 32) part[np++] = &P[i]; if (P[i].type == 8 && b->is_mx) tyre = &P[i]; break; }
    if (!kit) { free(d); return 0; }
    parts_source src[40]; int ns = 0; if (kit->nmat) src[ns++] = (parts_source){M + kit->mat, kit->nmat, 1};
    for (int k = 0; k < np && ns < 32; k++) if (part[k]->nmat) src[ns++] = (parts_source){M + part[k]->mat, part[k]->nmat, 1};
    o->floor = 1e9f; o->xmax = o->zmax = -1e9f; o->rest_at = m.at + (uint32_t)((const uint8_t*)b->rest - d); o->nodes = b->nodes; o->is_mx = b->is_mx; memcpy(o->rest, b->rest, sizeof o->rest);
    for (int k = -2; k < np; k++) {
        const parts_part* p = k == -2 ? kit : k == -1 ? tyre : part[k]; if (!p || (k >= 0 && p == tyre)) continue; parts_source s[42]; int c = 0;
        if (k >= 0 && p->nmat) s[c++] = (parts_source){M + p->mat, p->nmat, 1}; for (int j = 0; j < ns; j++) { s[c] = src[j]; if (k >= 0) s[c].chosen = 0; c++; } s[c++] = (parts_source){M + p->own, p->nown, 0};
        for (i = p->first; i < p->first + p->n; i++) {
            const parts_piece* q = &S[i]; if (q->level == 0) { if (q->floor < o->floor) o->floor = q->floor; if (q->xmax > o->xmax) o->xmax = q->xmax; if (q->zmax > o->zmax) o->zmax = q->zmax; }
            const parts_mat* t = parts_material(q->binding, s, c); if (!t || t->tex == ~0u || o->n[q->level] >= PARTS_MOST) continue;
            body_piece* w = &o->piece[q->level][o->n[q->level]++]; *w = q->d; w->tex = t->tex; w->cut = t->cut;
        }
    }
    free(d); return o->n[0] > 0;
}
