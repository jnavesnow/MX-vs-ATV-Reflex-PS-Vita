/* ui.pack behind the calls of fmt_db.h that the menus make */
#include "store.h"
#include <psp2/io/dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "../app/shared.h"
static FILE* g_file; static store_entry* E; static fmt_asset* A; static fmt_database D[16]; static int nd; static uint32_t ne;
fmt_install* store_open(const char* unused) {
    if (g_file) return (fmt_install*)g_file;
    FILE* f = fopen(DIR "ui.pack", "rb"); store_head h; if (!f || fread(&h, sizeof h, 1, f) != 1 || h.magic != STORE_MAGIC) { say("ui.pack missing or of another version"); if (f) fclose(f); return NULL; }
    ne = h.n; E = malloc(ne * sizeof *E); A = calloc(ne, sizeof *A); if (!E || !A || fread(E, sizeof *E, ne, f) != ne) { fclose(f); return NULL; }
    fmt_package* p = NULL;
    for (uint32_t i = 0; i < ne; i++) { /* grouped by database, then package */
        if (!nd || strcmp(D[nd - 1].name, E[i].db)) { if (nd == 16) break; D[nd].name = E[i].db; D[nd].packages = calloc(400, sizeof *p); nd++; p = NULL; }
        fmt_database* d = &D[nd - 1];
        if (!p || strcmp(p->name, E[i].pkg)) { if (d->npackages == 400) { say("ui.pack: %s has too many packages", d->name); break; } p = &d->packages[d->npackages++]; p->name = E[i].pkg; p->assets = &A[i]; p->database = d; }
        A[i].name = E[i].name; A[i].type = E[i].type; A[i].size = E[i].bytes; A[i].package = p; p->nassets++;
    }
    g_file = f; return (fmt_install*)f;
}
const store_entry* store_entry_of(const fmt_asset* a) { return &E[a - A]; }
const fmt_database* store_db(fmt_install* in, const char* name) { for (int i = 0; i < nd; i++) if (!strcasecmp(D[i].name, name)) return &D[i]; return NULL; }
int store_has_db(fmt_install* in, const char* name) { return store_db(in, name) != NULL || gfx_track_here(name); }
const fmt_package* store_package(const fmt_database* d, const char* name) { for (int i = 0; d && i < d->npackages; i++) if (!strcasecmp(d->packages[i].name, name)) return &d->packages[i]; return NULL; }
const fmt_asset* store_find(const fmt_package* p, const char* name, const char* type) { for (int i = 0; p && i < p->nassets; i++) if (!strcasecmp(p->assets[i].name, name) && !strcasecmp(p->assets[i].type, type)) return &p->assets[i]; return NULL; }
int store_read(fmt_install* in, const fmt_asset* a, fmt_buf* out) {
    const store_entry* e = store_entry_of(a); memset(out, 0, sizeof *out); out->data = malloc(e->bytes + 1); if (!out->data) return -1;
    if (fseek(g_file, e->at, SEEK_SET) || fread(out->data, 1, e->bytes, g_file) != e->bytes) { free(out->data); out->data = NULL; return -1; }
    out->size = e->bytes; return 0;
}
