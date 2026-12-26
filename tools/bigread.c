/* tools/bigread <game>: the memory one resource takes while it is read (packed + unpacked), the largest of every track; what the Vita's heap must have free while a track loads */
#include "fmt_db.h"
#include <stdio.h>
#include <string.h>
#include "rx_mem.h"
extern _Thread_local int fmt_head_only;
int main(int c, char** v) {
    fmt_install* in = fmt_install_open(v[1]); if (!in) return 1; char n[64];
    while (scanf("%63s%*[^\n]", n) == 1) { const fmt_database* db = fmt_install_db(in, n); if (!db) { printf("%s ?\n", n); continue; } double best = 0, bo = 0; char who[128] = "";
        for (int p = 0; p < db->npackages; p++) for (int k = 0; k < db->packages[p].nassets; k++) { const fmt_asset* a = &db->packages[p].assets[k]; if (!strcmp(a->type, "bink") || (!strcmp(a->type, "texture") && !rx_vita_pixels_read(a->name))) continue;
            if (a->size < 1 << 20) continue; fmt_buf b = {0}; if (fmt_install_read(in, a, &b)) continue; const double t = (a->size * (a->lzx ? 1. : 0.) + b.size) / 1048576; if (t > best) best = t, bo = a->size / 1048576., snprintf(who, sizeof who, "%s.%s", a->name, a->type); fmt_buf_free(&b); }
        printf("%6.1f MB (%.1f packed) %s %s\n", best, bo, n, who); }
}
