/* ---- sharper dirt near the rider ("dirt_detail" in settings.txt: 0 off, 1 high, 2 highest) ----
 * The pack's ground has 2 to 8 pixels a foot. Once the race is ready and the menus and the practice lot are out of memory, a thread that only gets what the others leave of the processors reads what the original
 * mixes its ground from (dirt/<LEVEL>.dirt) and mixes the squares of 32 x 32 cells near the camera with 512 and then 1024 pixels: as many as there is memory for. The drawing side alone decides what is mixed and where
 * to; each square fades in, and fades out into the pack's own where that is as sharp on this screen. Runs out of memory: goes first */
#include <psp2/io/fcntl.h>
#include "dirt_mix.h"
#define SHARP_MOST 12 /* pieces of 1024 x 1024, three to a block of 2 MB; a piece holds one such square or four of 512 x 512 */
typedef struct { int patch, sharp, state; /* 0 free, 1 being mixed, 2 there */ uint32_t used; double since; uint8_t* at; SceGxmTexture tex; } sharp_slot;
static struct {
    volatile int go, job, ready, failed, stop, gone; SceUID thread; pool pool; dirt_head h; uint32_t* pic[2][4]; uint32_t* where; dirt_work* work; int pieces, n, full; sharp_slot s[SHARP_MOST * 4]; char path[96];
    uint32_t made[2], us[2]; double tried;
} SH = {.pool = {0, 0, SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, 0, 1}};
/* the thread */
static int sharp_read(SceUID f, void* to, uint32_t n) { for (uint32_t at = 0; at < n;) { const uint32_t k = n - at < 65536 ? n - at : 65536; if (sceIoRead(f, (uint8_t*)to + at, k) != (int)k) return 0; at += k; sceKernelDelayThread(500); } return 1; } /* the songs read from the card too */
static int sharp_picture(SceUID f, uint32_t packed, uint32_t w, uint32_t* to) {
    enum { IN = 32768 }; uint8_t* in = malloc(IN); z_stream z; memset(&z, 0, sizeof z); if (!in || inflateInit(&z) != Z_OK) { free(in); return 0; }
    uint8_t row[3 * 256], was[3] = {0}; uint32_t left = packed, done = 0; const uint32_t all = w * w; int ok = 1;
    while (ok && done < all && !SH.stop) {
        const uint32_t n = all - done < 256 ? all - done : 256; z.next_out = row; z.avail_out = n * 3;
        while (ok && z.avail_out) { if (!z.avail_in) { const uint32_t k = left < IN ? left : IN; if (!k || !sharp_read(f, in, k)) { ok = 0; break; } left -= k; z.next_in = in; z.avail_in = k; } const int e = inflate(&z, Z_NO_FLUSH); if (e != Z_OK && !(e == Z_STREAM_END && !z.avail_out)) ok = 0; }
        for (uint32_t i = 0; ok && i < n; i++) { for (int c = 0; c < 3; c++) was[c] += row[i * 3 + c]; to[done + i] = was[0] | was[1] << 8 | (uint32_t)was[2] << 16; } done += n;
    }
    inflateEnd(&z); free(in); return ok && !SH.stop;
}
static int sharp_open(SceUID f) {
    if (!sharp_read(f, &SH.h, sizeof SH.h) || SH.h.magic != DIRT_MAGIC || (int)SH.h.samples != g_n || SH.h.cells != 32) { say("dirt: %s is of another version", SH.path); return 0; }
    uint32_t need[2] = {0}, at = sizeof SH.h; const uint32_t n = SH.h.side * SH.h.side + 1; for (int s = 0; s < 2; s++) for (int k = 0; k < 4; k++) if (SH.h.packed[s][k]) need[s] += SH.h.w[s][k] * SH.h.w[s][k] * 4;
    const uint32_t have = heap_free(), keep = 9u << 20; const int both = have >= need[0] + need[1] + keep; if (have < need[0] + keep) { say("dirt: %u KB of the heap free, %u needed", (unsigned)(have >> 10), (unsigned)((need[0] + keep) >> 10)); return 0; }
    for (int s = 0; s < 2; s++) for (int k = 0; k < 4; k++) {
        const uint32_t p = SH.h.packed[s][k], w = SH.h.w[s][k]; if (!p) { SH.pic[s][k] = SH.pic[0][k]; continue; }
        if ((!s || both) && (!(SH.pic[s][k] = malloc(w * w * 4)) || !sharp_picture(f, p, w, SH.pic[s][k]))) return 0; at += p; sceIoLseek32(f, at, SCE_SEEK_SET);
    }
    if (!(SH.where = malloc(n * 4)) || !(SH.work = memalign(16, sizeof *SH.work)) || !sharp_read(f, SH.where, n * 4)) return 0; if (!both) SH.full = 1; /* the finest squares cannot be mixed */
    say("dirt: %s read after %.1f s; %u KB of the heap, %u left%s", SH.path, now_ms() / 1000, (unsigned)((need[0] + (both ? need[1] : 0)) >> 10), (unsigned)(heap_free() >> 10), both ? "" : ", not for the finest"); return 1;
}
static int sharp_thread(SceSize n, void* a) {
    static uint8_t raw[34 * 34 * 9], z[34 * 34 * 9 + 512]; dirt_src src = {&SH.h}; SceUID f = sceIoOpen(SH.path, SCE_O_RDONLY, 0); if (f < 0) { say("dirt: no %s", SH.path); __atomic_store_n(&SH.failed, 1, __ATOMIC_RELEASE); goto end; }
    if (!sharp_open(f)) { __atomic_store_n(&SH.failed, 1, __ATOMIC_RELEASE); goto end; } for (int s = 0; s < 2; s++) for (int k = 0; k < 4; k++) src.pic[s][k] = SH.pic[s][k]; __atomic_store_n(&SH.ready, 1, __ATOMIC_RELEASE);
    while (!SH.stop) {
        const int j = __atomic_load_n(&SH.job, __ATOMIC_ACQUIRE) - 1; if (j < 0) { sceKernelDelayThread(4000); continue; } sharp_slot* s = &SH.s[j]; const uint32_t at = SH.where[s->patch], len = SH.where[s->patch + 1] - at; uLongf got = sizeof raw; const uint64_t t = sceKernelGetProcessTimeWide();
        if (len > sizeof z || sceIoLseek32(f, at, SCE_SEEK_SET) < 0 || sceIoRead(f, z, len) != (int)len || uncompress(raw, &got, z, len) != Z_OK || got != sizeof raw) { say("dirt: square %d cannot be read", s->patch); __atomic_store_n(&SH.failed, 1, __ATOMIC_RELEASE); break; }
        dirt_make(&src, s->sharp, s->patch % SH.h.side, s->patch / SH.h.side, raw, SH.work, s->at, NULL); SH.us[s->sharp] += (uint32_t)(sceKernelGetProcessTimeWide() - t); SH.made[s->sharp]++;
        __sync_synchronize(); __atomic_store_n(&SH.job, 0, __ATOMIC_RELEASE);
    }
end: if (f >= 0) sceIoClose(f); __atomic_store_n(&SH.gone, 1, __ATOMIC_RELEASE); return 0;
}
/* the drawing side */
static void sharp_give_up(const char* why) { /* a picture later nothing of it is drawn any more, two later it is freed */
    if (SH.go < 0) return; say("dirt: put away: %s", why); SH.go = -1; __atomic_store_n(&SH.stop, 1, __ATOMIC_RELEASE);
}
static void sharp_end(void) { if (!SH.go) return; SH.go = -1; __atomic_store_n(&SH.stop, 1, __ATOMIC_RELEASE); for (int i = 0; i < 3000 && SH.thread > 0 && !__atomic_load_n(&SH.gone, __ATOMIC_ACQUIRE); i++) sceKernelDelayThread(1000); } /* before the program is left */
static void sharp_free(void) {
    if (!SH.thread || !__atomic_load_n(&SH.gone, __ATOMIC_ACQUIRE)) return; vita2d_wait_rendering_done(); sceKernelWaitThreadEnd(SH.thread, NULL, NULL); sceKernelDeleteThread(SH.thread); SH.thread = 0; pool_free(&SH.pool); SH.n = 0;
    for (int k = 0; k < 4; k++) { if (SH.pic[1][k] != SH.pic[0][k]) free(SH.pic[1][k]); free(SH.pic[0][k]); SH.pic[0][k] = SH.pic[1][k] = NULL; } free(SH.where); free(SH.work); SH.where = NULL; SH.work = NULL;
}
static int sharp_blocks(void) { /* one more block of 2 MB, as long as enough stays for the riders to come and whatever else */
    SceKernelFreeMemorySizeInfo m; memset(&m, 0, sizeof m); m.size = sizeof m; const int wide = SH.full || g_set.dirt_detail < 2; /* only the 512s: one block is enough for all of them */ if (SH.pieces >= (wide ? 3 : SHARP_MOST) || sceKernelGetFreeMemorySize(&m) < 0) return 0;
    const uint32_t riders = g_online > A.n + 1 ? (g_online - 1 - A.n) * (1u << 20) : 0; if ((uint32_t)m.size_cdram < (2u << 20) + (3u << 20) + riders) return 0;
    uint8_t* p = gpu(&SH.pool, 3 * DIRT_BYTES(1024)); if (!p) return 0; const int first = SH.pieces; SH.pieces += 3;
    for (int k = first; k < SH.pieces; k++, p += DIRT_BYTES(1024)) { const int small = wide || k == 0 || k == 3 || k == 6, many = small ? 4 : 1, S = small ? 512 : 1024; for (int i = 0; i < many; i++) { sharp_slot* s = &SH.s[SH.n++]; memset(s, 0, sizeof *s); s->patch = -1; s->sharp = !small; s->at = p + i * DIRT_BYTES(512);
        sceGxmTextureInitSwizzled(&s->tex, s->at, SCE_GXM_TEXTURE_FORMAT_UBC1_ABGR, S, S, small ? 7 : 8); sceGxmTextureSetUAddrMode(&s->tex, SCE_GXM_TEXTURE_ADDR_CLAMP); sceGxmTextureSetVAddrMode(&s->tex, SCE_GXM_TEXTURE_ADDR_CLAMP);
        sceGxmTextureSetMinFilter(&s->tex, SCE_GXM_TEXTURE_FILTER_LINEAR); sceGxmTextureSetMagFilter(&s->tex, SCE_GXM_TEXTURE_FILTER_LINEAR); sceGxmTextureSetMipFilter(&s->tex, SCE_GXM_TEXTURE_MIP_FILTER_ENABLED); } }
    say("dirt: %d MB for %d squares; video %d KB free", SH.pieces / 3 * 2, SH.n, (int)((m.size_cdram >> 10) - 2048)); return 1;
}
static float sharp_away(int patch, const float eye[3]) { /* from the camera to the square */
    const float w = 32 * g_ti.spacing, x0 = g_ti.min_x + patch % (int)SH.h.side * w, z1 = g_ti.max_z - patch / (int)SH.h.side * w, dx = fmaxf(fmaxf(x0 - eye[0], eye[0] - x0 - w), 0), dz = fmaxf(fmaxf(z1 - w - eye[2], eye[2] - z1), 0); return sqrtf(dx * dx + dz * dz);
}
static const float SHARP_FAR[2] = {45, 24}; /* feet: gone from here on, whole two thirds of the way */
static void sharp_next(const float eye[3], const float at[3], const float v[3]) { /* once a picture: what is to be mixed next. at, v: the bike and how fast it goes */
    static int hits; if (SH.go < 0) { sharp_free(); return; } if (!g_set.dirt_detail ) return; const double now = now_ms();
    if (!SH.go) { /* the race runs, and the others are in */
        static double from; if (!from) from = now, hits = g_guard_hits; if (now - from < 2000 || (g_online && A.n < g_online - 1 && now - from < 20000)) return; SH.go = 1; snprintf(SH.path, sizeof SH.path, DIR "dirt/%s.dirt", g_choice.ev.level);
        SH.thread = sceKernelCreateThread("dirt", sharp_thread, 191, 0x8000, 0, SCE_KERNEL_CPU_MASK_USER_ALL, NULL); if (SH.thread < 0 || sceKernelStartThread(SH.thread, 0, NULL) < 0) { SH.thread = 0; SH.go = -1; say("dirt: no thread"); } return;
    }
    if (SH.failed) { sharp_give_up("it cannot be made"); return; } if (g_guard_hits != hits || (g_guard_on && heap_free() < HEAP_LIMIT + (2u << 20))) { sharp_give_up("the memory is needed"); return; }
    if (!__atomic_load_n(&SH.ready, __ATOMIC_ACQUIRE) || __atomic_load_n(&SH.job, __ATOMIC_ACQUIRE)) return;
    for (int i = 0; i < SH.n; i++) if (SH.s[i].state == 1) SH.s[i].state = 2, SH.s[i].since = now, SH.s[i].used = g_frame;
    if (now - SH.tried > 700) { SH.tried = now; if (SH.pieces < SHARP_MOST && sharp_blocks()) return; }
    if (!SH.n) return; const int side = SH.h.side; const float w = 32 * g_ti.spacing, ahead[3] = {at[0] + v[0] * 0.35f, 0, at[2] + v[2] * 0.35f}; const float fast = sqrtf(v[0] * v[0] + v[2] * v[2]);
    const int cx = (int)floorf((eye[0] - g_ti.min_x) / w), cz = (int)floorf((g_ti.max_z - eye[2]) / w);
    for (int sharp = 0; sharp < (g_set.dirt_detail > 1 && !SH.full && fast < 90 ? 2 : 1); sharp++) { /* the wide ones first */
        int slots = 0; for (int i = 0; i < SH.n; i++) slots += SH.s[i].sharp == sharp; int best = -1; float least = 1e9f; int want[49], nw = 0; float how[49];
        for (int z = cz - 3; z <= cz + 3; z++) for (int x = cx - 3; x <= cx + 3; x++) { if (x < 0 || z < 0 || x >= side || z >= side) continue; const int p = z * side + x; const float d = sharp_away(p, eye); if (d >= SHARP_FAR[sharp]) continue; const float o = d + 0.5f * sharp_away(p, ahead); int k = nw++; while (k && how[k - 1] > o) how[k] = how[k - 1], want[k] = want[k - 1], k--; how[k] = o; want[k] = p; }
        if (nw > slots) nw = slots; for (int k = 0; k < nw && best < 0; k++) { int i = 0; while (i < SH.n && !(SH.s[i].sharp == sharp && SH.s[i].patch == want[k])) i++; if (i == SH.n) best = want[k], least = how[k]; }
        if (best < 0) continue; int to = -1; float far = -1;
        for (int i = 0; i < SH.n; i++) { sharp_slot* s = &SH.s[i]; if (s->sharp != sharp || s->used + 3 >= g_frame) { if (s->sharp != sharp || s->state) continue; } int k = 0; while (k < nw && want[k] != s->patch) k++; if (s->state && k < nw) continue; const float d = s->state == 2 ? sharp_away(s->patch, eye) : 1e9f; if (d > far) far = d, to = i; }
        if (to < 0) { for (int i = 0; i < SH.n; i++) { sharp_slot* s = &SH.s[i]; int k = 0; while (k < nw && want[k] != s->patch) k++; if (s->sharp == sharp && s->state == 2 && k == nw) { const float d = sharp_away(s->patch, eye); if (d > far) far = d, to = i; } } if (to >= 0) SH.s[to].state = 3, SH.s[to].patch = -1; return; } /* let go: free 3 pictures from now */
        sharp_slot* s = &SH.s[to]; s->patch = best; s->state = 1; __atomic_store_n(&SH.job, to + 1, __ATOMIC_RELEASE); return;
    }
}
/* over the square that was just drawn, or instead of it: 1 if the pack's own is not to be seen */
static int sharp_square(const square* q, const float vp[16], const float eye[3]) {
    if (SH.go <= 0 || !SH.n || !g_set.dirt_detail) return 0; if (square_out(q, vp)) return 1; const int p = (q->r >> 5) * SH.h.side + (q->c >> 5); const float d = sharp_away(p, eye); const double now = now_ms(); sharp_slot* two[2] = {0}; float a[2] = {0};
    for (int i = 0; i < SH.n; i++) { sharp_slot* s = &SH.s[i]; if (s->patch != p || s->state != 2 || (s->sharp && g_set.dirt_detail < 2)) continue; const float near = fminf((SHARP_FAR[s->sharp] - d) / (SHARP_FAR[s->sharp] / 3), 1), t = fminf((now - s->since) / 350.0, 1), v = near < t ? near : t; if (v > 0.01f) two[s->sharp] = s, a[s->sharp] = v; }
    if (!two[0] && !two[1]) return 0; const int whole = a[1] > 0.99f ? 1 : a[0] > 0.99f ? 0 : -1; if (whole < 0) square_draw(q, 0, vp);
    for (int k = whole > 0 ? 1 : 0; k < 2; k++) {
        if (!two[k]) continue; two[k]->used = g_frame; if (k == whole) sceGxmSetFragmentProgram(g_ctx, g_fsolid); else { const float t[4] = {1, 1, 1, a[k]}; tinted(g_fcut, t); }
        sceGxmSetFragmentTexture(g_ctx, 0, &two[k]->tex); draw(3, vp, q->v, g_gi[0], g_gn[0]);
    }
    sceGxmSetFragmentProgram(g_ctx, g_fsolid); return 1;
}
static void sharp_say(void) { if (SH.go > 0 && SH.ready) { static uint32_t was; if (was != SH.made[0] + SH.made[1]) say("   dirt: %u + %u squares mixed, %.0f and %.0f ms each, %d MB, heap free %u KB", (unsigned)SH.made[0], (unsigned)SH.made[1], SH.made[0] ? SH.us[0] / 1000.0 / SH.made[0] : 0, SH.made[1] ? SH.us[1] / 1000.0 / SH.made[1] : 0, SH.pieces / 3 * 2, (unsigned)(heap_free() >> 10)); was = SH.made[0] + SH.made[1]; } }
