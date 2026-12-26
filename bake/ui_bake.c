/* ui_bake <out> : ui.pack from the game's own databases (ui/store.h) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fmt_db.h"
#include "fmt_texture.h"
#include "../ui/store.h"
#undef fmt_install_open
#undef fmt_install_db
#undef fmt_install_has_db
#undef fmt_db_package
#undef fmt_package_find
#undef fmt_install_read
static store_entry* E; static uint8_t** D; static int n;
static unsigned order(unsigned x, unsigned y, unsigned w, unsigned h) {
    unsigned out = 0, s = 0; while ((2u << s) <= (w < h ? w : h)) s++;
    for (unsigned b = 0; b < s; b++) out |= (y >> b & 1) << (2 * b) | (x >> b & 1) << (2 * b + 1);
    return out | ((w > h ? x : y) >> s) << (2 * s);
}
static uint8_t* blocks(const uint8_t* in, int w, int h, int bs, store_entry* e) { /* the original's own blocks, reordered; padding repeats the last ones */
    int pw = 8, ph = 8; while (pw < w) pw *= 2; while (ph < h) ph *= 2; const int bw = (w + 3) / 4, bh = (h + 3) / 4, qw = pw / 4, qh = ph / 4;
    uint8_t* o = malloc((size_t)qw * qh * bs);
    for (int y = 0; y < qh; y++) for (int x = 0; x < qw; x++) memcpy(o + order(x, y, qw, qh) * bs, in + ((y < bh ? y : bh - 1) * bw + (x < bw ? x : bw - 1)) * bs, bs);
    e->w = w; e->h = h; e->pw = pw; e->ph = ph; e->bytes = qw * qh * bs; return o;
}
static void take(fmt_install* in, const char* db, const fmt_package* p, const fmt_asset* a) {
    fmt_buf b = {0}; if (fmt_install_read(in, a, &b)) return;
    E = realloc(E, (n + 1) * sizeof *E); D = realloc(D, (n + 1) * sizeof *D); store_entry* e = &E[n]; memset(e, 0, sizeof *e);
    if (strlen(db) > 31 || strlen(p->name) > 63 || strlen(a->name) > 63 || strlen(a->type) > 15) { printf("name too long: %s %s %s\n", p->name, a->name, a->type); return; }
    strcpy(e->db, db); strcpy(e->pkg, p->name); strcpy(e->name, a->name); strcpy(e->type, a->type);
    D[n] = b.data; e->bytes = b.size; fmt_texture t;
    if (!strcmp(a->type, "texture")) {
        if (!strcmp(a->name, "CompassTile") && b.size >= 120 + 5760 && !memcmp(b.data + 0x34, "DXT5", 4)) { D[n] = blocks(b.data + 120, 180, 32, 16, e); e->kind = STORE_DXT5; }
        else if (fmt_texture_parse(b.data, b.size, &t)) { printf("left out: %s %s\n", p->name, a->name); return; }
        else {
            const fmt_tex_mip* m = &t.mips[0];
            if (strstr(a->name, "Mask") && strcmp(p->name, "MXUI_Streaming")) { /* a fading mask: its red across the middle, in 64 columns */
                uint8_t* px = malloc((size_t)m->width * m->height * 4); int up = 0; if (!fmt_texture_decode_rgba8(&t, 0, 0, px)) {
                    E = realloc(E, (n + 2) * sizeof *E); D = realloc(D, (n + 2) * sizeof *D); e = &E[n]; E[n + 1] = *e; D[n + 1] = D[n]; strcpy(e->type, "maskrow"); e->bytes = 64; D[n] = malloc(64);
                    for (int i = 0; i < 64; i++) { const int x = i * m->width / 64; D[n][i] = px[((m->height / 2) * m->width + x) * 4]; for (int y = 0; y < m->height; y++) { const int k = abs(px[(y * m->width + x) * 4] - D[n][i]); if (k > up) up = k; } }
                    printf("mask %s %dx%d: %d %d %d %d %d, changes by %d upwards\n", a->name, m->width, m->height, D[n][0], D[n][8], D[n][32], D[n][56], D[n][63], up); n++; e = &E[n]; } free(px); }
            const int dxt = t.format == FMT_TEX_DXT1 ? 8 : t.format == FMT_TEX_DXT5 ? 16 : 0;
            if (dxt) { D[n] = blocks(t.data + m->offset, m->width, m->height, dxt, e); e->kind = dxt == 8 ? STORE_DXT1 : STORE_DXT5; }
            else { const int w = m->width, h = m->height, s = (w + 7) & ~7; uint8_t *px = malloc((size_t)w * h * 4), *o = calloc((size_t)s * h, 4); if (fmt_texture_decode_rgba8(&t, 0, 0, px)) { printf("not decoded: %s\n", a->name); return; }
                for (int y = 0; y < h; y++) for (int x = 0; x < s; x++) memcpy(o + (y * s + x) * 4, px + (y * w + (x < w ? x : w - 1)) * 4, 4);
                D[n] = o; e->kind = STORE_RGBA; e->w = w; e->h = e->ph = h; e->pw = s; e->bytes = s * h * 4; free(px); }
        }
    }
    n++;
}
static int skip(const char* pkg) { static const char* const no[] = {".FRE", ".GER", ".ITA", ".SPA", "Splitscreen", "Demo.", "FrontEndIntro", "VideoRenderTarget"}; for (unsigned i = 0; i < sizeof no / sizeof *no; i++) if (strstr(pkg, no[i])) return 1; return 0; }
int main(int c, char** v) {
    fmt_install* in = fmt_install_open(DATA_DIR "/game"); if (!in) return 1;
    static const char* const dbs[] = {"MXUI", "MXUI_DLC001", "MXUI_DLC003", "MXUI_DLC004", "MXUI_DLC005", "MXUI_Streaming", "MXTables_Default", "MXTables_DLC003", "MXTables_DLC004", "MXTables_DLC005"};
    for (int i = 0; i < 10; i++) { const fmt_database* d = fmt_install_has_db(in, dbs[i]) ? fmt_install_db(in, dbs[i]) : NULL; for (int p = 0; d && p < d->npackages; p++) if (!skip(d->packages[p].name)) for (int a = 0; a < d->packages[p].nassets; a++) take(in, dbs[i], &d->packages[p], &d->packages[p].assets[a]); }
    const fmt_database* d = fmt_install_db(in, "RiderUIAnimations"); const fmt_package* p = d ? fmt_db_package(d, "Base") : NULL; const fmt_asset* a = p ? fmt_package_find(p, "SC_RU_HC_Anim_NoLoop_01", "anim") : NULL; if (a) take(in, "RiderUIAnimations", p, a);
    /* the same bytes once */
    uint32_t at = sizeof(store_head) + n * sizeof *E; uint8_t* own = calloc(n, 1); uint64_t* h = calloc(n, 8); long tex = 0;
    for (int i = 0; i < n; i++) {
        h[i] = 1469598103934665603ull; for (uint32_t k = 0; k < E[i].bytes; k++) h[i] = (h[i] ^ D[i][k]) * 1099511628211ull;
        int j = 0; while (j < i && !(own[j] && h[j] == h[i] && E[j].bytes == E[i].bytes)) j++;
        if (j < i) { E[i].at = E[j].at; continue; }
        at = (at + 15) & ~15u; own[i] = 1; E[i].at = at; at += E[i].bytes; if (E[i].kind) tex += E[i].bytes;
    }
    FILE* f = fopen(v[1], "wb"); const store_head H = {STORE_MAGIC, n}; fwrite(&H, sizeof H, 1, f); fwrite(E, sizeof *E, n, f);
    for (int i = 0; i < n; i++) if (own[i]) { fseek(f, E[i].at, SEEK_SET); fwrite(D[i], 1, E[i].bytes, f); }
    fclose(f); printf("%s: %d entries, %.1f MB, pictures %.1f MB\n", v[1], n, at / 1048576.0, tex / 1048576.0); return 0;
}
