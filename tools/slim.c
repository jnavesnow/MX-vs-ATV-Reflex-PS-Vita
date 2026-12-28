/* slim <game> <out>: the packages named in build/opens.txt without their textures' pixels and their films (compat/patch_sources.py has the format and the reader), every other file as it is.
 * A texture keeps a first chunk of 2 KB, unpacked: the core reads its sizes there and nothing else, except of those rx_vita_keep_pixels names.
 * Only what is kept is read, and only a texture's first chunk is unpacked (fmt_head_only): a third of the bytes, and none of the pictures. RX_THREADS files at a time. */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include "fmt_db.h"
#include "fmt_lzx.h"
#include "rx_vita_mem.h"
extern _Thread_local int fmt_head_only;
typedef struct { uint64_t off; uint32_t len, at; const uint8_t* own; } range;
static int keep(const char* n) { return rx_vita_pixels_read(n); }
static int order(const void* a, const void* b) { const range *x = a, *y = b; return x->off < y->off ? -1 : x->off > y->off; }
static fmt_install* in; static char** V; static struct { char* rel; uint64_t size; } *W; static int nw, next, files, failed; static double before, after; static pthread_mutex_t M = PTHREAD_MUTEX_INITIALIZER;
static int larger(const void* a, const void* b) { const uint64_t x = *(uint64_t*)((char*)a + sizeof(char*)), y = *(uint64_t*)((char*)b + sizeof(char*)); return x > y ? -1 : x < y; }
static int copy(FILE* from, uint64_t off, uint64_t n, FILE* to, uint8_t* buf, size_t cap) { if (fseeko(from, off, SEEK_SET)) return 1; while (n) { const size_t k = n < cap ? n : cap; if (fread(buf, 1, k, from) != k || fwrite(buf, 1, k, to) != k) return 1; n -= k; } return 0; }
static int one(const char* rel, uint64_t size, uint8_t* buf, size_t cap) {
    char a[1200], b[1200], db[200]; snprintf(a, sizeof a, "%s/%s", V[1], rel); snprintf(b, sizeof b, "%s/%s", V[2], rel); FILE* f = fopen(a, "rb"); if (!f) return printf("%s: cannot be read\n", rel), 1; setvbuf(f, NULL, _IONBF, 0);
    remove(b); FILE* o = fopen(b, "wb"); /* a new file: the old one may be linked elsewhere */ if (!o) return printf("%s: cannot be written\n", b), 1; setvbuf(o, NULL, _IOFBF, 1 << 20);
    snprintf(db, sizeof db, "%s", strrchr(rel, '/') ? strrchr(rel, '/') + 1 : rel); char* e = strstr(db, ".dx9.package"); const fmt_database* D = NULL; if (e) { *e = 0; D = fmt_install_db(in, db); } if (e && !D) printf("%s: kept whole\n", rel);
    uint64_t at = size; int bad = 0;
    if (!D) bad = copy(f, 0, size, o, buf, cap);
    else {
        int n = 0, room = 0; for (int i = 0; i < D->npackages; i++) room += D->packages[i].nassets; range* r = calloc(room + 1, sizeof *r); fmt_head_only = 1;
        for (int i = 0; i < D->npackages; i++) if (!strcasecmp(D->packages[i].file, db)) for (int k = 0; k < D->packages[i].nassets; k++) {
            const fmt_asset* s = &D->packages[i].assets[k]; range* q = &r[n++]; q->off = s->offset; q->len = s->size; if ((strcasecmp(s->type, "texture") || keep(s->name)) && strcasecmp(s->type, "bink") || s->size <= 2100) continue;
            if (!s->lzx) { q->len = 2048; continue; } fmt_buf u; if (fmt_install_read(in, s, &u)) { printf("%s %s cannot be read: kept whole\n", db, s->name); continue; } if (u.size < 2048) { fmt_buf_free(&u); continue; }
            uint8_t* h = calloc(1, 12 + 2048); const uint32_t w[3] = {12 + 2048, 2048, 2048}; memcpy(h, w, 12); memcpy(h + 12, u.data, 2048); fmt_buf_free(&u); q->own = h; q->len = 12 + 2048;
        }
        fmt_head_only = 0; qsort(r, n, sizeof *r, order); int m = 0; for (int i = 0; i < n; i++) { if (m && !r[i].own && !r[m - 1].own && r[i].off <= r[m - 1].off + r[m - 1].len + 64) { const uint64_t end = r[i].off + r[i].len; if (end > r[m - 1].off + r[m - 1].len) r[m - 1].len = end - r[m - 1].off; } else r[m++] = r[i]; }
        at = 24 + 16ull * m; for (int i = 0; i < m; i++) { at = (at + 15) & ~15ull; r[i].at = at / 16; at += r[i].len; }
        const uint32_t h[6] = {0x4c535852, 0x00314d49, size, size >> 32, m, 0}; fwrite(h, 24, 1, o); for (int i = 0; i < m; i++) fwrite(&r[i], 16, 1, o); static const char zero[16]; uint64_t t = 24 + 16ull * m;
        for (int i = 0; i < m && !bad; i++) { fwrite(zero, 1, -t & 15, o); t += -t & 15; if (r[i].off + (r[i].own ? 0 : r[i].len) > size) { printf("%s: outside\n", db); bad = 1; } else if (r[i].own) fwrite(r[i].own, 1, r[i].len, o); else bad = copy(f, r[i].off, r[i].len, o, buf, cap); t += r[i].len; }
        for (int i = 0; i < m; i++) free((void*)r[i].own); free(r);
    }
    fclose(f); bad |= ferror(o) != 0; bad |= fclose(o) != 0; if (bad) printf("%s: not written whole\n", rel); pthread_mutex_lock(&M); files++; before += size; after += at; pthread_mutex_unlock(&M); return bad;
}
static void* work(void* x) {
    const size_t cap = 4 << 20; uint8_t* buf = malloc(cap); for (;;) { pthread_mutex_lock(&M); const int i = failed ? nw : next < nw ? next++ : nw; pthread_mutex_unlock(&M); if (i >= nw) break; if (one(W[i].rel, W[i].size, buf, cap)) { pthread_mutex_lock(&M); failed = 1; pthread_mutex_unlock(&M); } } free(buf); return x;
}
int main(int c, char** v) {
    if (c < 3) return 1; V = v; in = fmt_install_open(v[1]); FILE* list = fopen(DATA_DIR "/opens.txt", "r"); char l[600], b[1200]; if (!in || !list) return printf("no game in %s\n", v[1]), 1;
    while (fgets(l, sizeof l, list)) {
        l[strcspn(l, "\r\n")] = 0; char* rel = strstr(l, "/game/"); rel = rel ? rel + 6 : l; snprintf(b, sizeof b, "%s/%s", v[1], rel); struct stat st; if (!*rel || stat(b, &st) || !S_ISREG(st.st_mode)) continue;
        snprintf(b, sizeof b, "%s/%s", v[2], rel); for (char* p = b + strlen(v[2]) + 1; (p = strchr(p, '/')); p++) { *p = 0; mkdir(b, 0755); *p = '/'; } W = realloc(W, (nw + 1) * sizeof *W); W[nw].rel = strdup(rel); W[nw++].size = st.st_size;
    }
    fclose(list); qsort(W, nw, sizeof *W, larger); int n = getenv("RX_THREADS") ? atoi(getenv("RX_THREADS")) : 4; if (n < 1) n = 1; if (n > 16) n = 16; pthread_t th[16]; for (int i = 0; i < n; i++) pthread_create(&th[i], NULL, work, NULL); for (int i = 0; i < n; i++) pthread_join(th[i], NULL);
    printf("%d files, %.2f GB -> %.2f GB\n", files, before / 1e9, after / 1e9); return failed || files != nw;
}
