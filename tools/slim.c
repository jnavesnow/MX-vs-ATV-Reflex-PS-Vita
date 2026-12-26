/* slim <game> <out>: the packages named in build/opens.txt without their textures' pixels and their films (compat/patch_sources.py has the format and the reader), every other file as it is.
 * A texture keeps a first chunk of 2 KB, unpacked: the core reads its sizes there and nothing else, except of those rx_vita_keep_pixels names */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include "fmt_db.h"
#include "fmt_lzx.h"
#include "rx_vita_mem.h"
typedef struct { uint64_t off; uint32_t len, at; const uint8_t* own; } range;
static int keep(const char* n) { return rx_vita_pixels_read(n); }
static int order(const void* a, const void* b) { const range *x = a, *y = b; return x->off < y->off ? -1 : x->off > y->off; }
int main(int c, char** v) {
    fmt_install* in = fmt_install_open(v[1]); FILE* list = fopen(DATA_DIR "/opens.txt", "r"); char l[600], a[1200], b[1200]; double before = 0, after = 0; int files = 0; if (!in || !list) return 1;
    while (fgets(l, sizeof l, list)) {
        l[strcspn(l, "\n")] = 0; char* rel = strstr(l, "/game/"); rel = rel ? rel + 6 : l; snprintf(a, sizeof a, "%s/%s", v[1], rel); snprintf(b, sizeof b, "%s/%s", v[2], rel); struct stat st; if (stat(a, &st) || !S_ISREG(st.st_mode)) continue;
        for (char* p = b + strlen(v[2]) + 1; (p = strchr(p, '/')); p++) { *p = 0; mkdir(b, 0755); *p = '/'; } FILE* f = fopen(a, "rb"); uint8_t* d = malloc(st.st_size + 1); if (fread(d, 1, st.st_size, f) != st.st_size) return 1; fclose(f); remove(b); f = fopen(b, "wb"); /* a new file: the old one may be linked elsewhere */ files++; before += st.st_size;
        char db[200]; snprintf(db, sizeof db, "%s", strrchr(rel, '/') ? strrchr(rel, '/') + 1 : rel); char* e = strstr(db, ".dx9.package"); const fmt_database* D = NULL; if (e) { *e = 0; D = fmt_install_db(in, db); } if (e && !D) printf("%s: kept whole\n", rel);
        if (!D) { fwrite(d, 1, st.st_size, f); after += st.st_size; fclose(f); free(d); continue; }
        int n = 0, cap = 0; for (int i = 0; i < D->npackages; i++) cap += D->packages[i].nassets; range* r = calloc(cap + 1, sizeof *r);
        for (int i = 0; i < D->npackages; i++) if (!strcasecmp(D->packages[i].file, db)) for (int k = 0; k < D->packages[i].nassets; k++) {
            const fmt_asset* s = &D->packages[i].assets[k]; range* o = &r[n++]; o->off = s->offset; o->len = s->size; if ((strcasecmp(s->type, "texture") || keep(s->name)) && strcasecmp(s->type, "bink") || s->size <= 2100) continue;
            if (!s->lzx) { o->len = 2048; continue; } fmt_buf u; uint8_t* h = calloc(1, 12 + 2048); if (fmt_install_read(in, s, &u) ) { printf("%s %s cannot be read: kept whole\n", db, s->name); free(h); continue; } if (u.size < 2048) { fmt_buf_free(&u); free(h); continue; } const uint32_t w[3] = {12 + 2048, 2048, 2048}; memcpy(h, w, 12); memcpy(h + 12, u.data, 2048); fmt_buf_free(&u); o->own = h; o->len = 12 + 2048;
        }
        qsort(r, n, sizeof *r, order); int m = 0; for (int i = 0; i < n; i++) { if (m && !r[i].own && !r[m - 1].own && r[i].off <= r[m - 1].off + r[m - 1].len + 64) { const uint64_t end = r[i].off + r[i].len; if (end > r[m - 1].off + r[m - 1].len) r[m - 1].len = end - r[m - 1].off; } else r[m++] = r[i]; }
        uint64_t at = 24 + 16ull * m; for (int i = 0; i < m; i++) { at = (at + 15) & ~15ull; r[i].at = at / 16; at += r[i].len; }
        const uint32_t h[6] = {0x4c535852, 0x00314d49, st.st_size, (uint64_t)st.st_size >> 32, m, 0}; fwrite(h, 24, 1, f); for (int i = 0; i < m; i++) fwrite(&r[i], 16, 1, f); static const char zero[16]; for (int i = 0; i < m; i++) { const long t = ftell(f); fwrite(zero, 1, -t & 15, f); if (r[i].off + (r[i].own ? 0 : r[i].len) > st.st_size) return printf("%s: outside\n", db), 1; fwrite(r[i].own ? r[i].own : d + r[i].off, 1, r[i].len, f); }
        after += at; fclose(f); free(d); free(r);
    }
    printf("%d files, %.2f GB -> %.2f GB\n", files, before / 1e9, after / 1e9); return 0;
}
