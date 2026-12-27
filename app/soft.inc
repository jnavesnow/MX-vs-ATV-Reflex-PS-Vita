/* ---- the race without a new start of the program ----
 * While the menus are up, both cores start up (over a minute on a Vita), the practice lot's art is read, and all of it waits (pre_begin). When a race is chosen, the menus' memory, files and pictures
 * are given back, the program's own variables begin anew, except the few those threads use (begin_anew), and main goes on as if just started: the lot stands ready. Whatever is not as expected falls
 * back to the new start of the program (go_to). Off with practice_lot=0 or preload=0. */
static void* pre_art(void* unused) { sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(), SCE_KERNEL_CPU_MASK_USER_1); pre_behind(); const int ok = lot_pack(&g_pre.a); g_pre.art_ok = ok; PRE_SET(art_done, 1); return NULL; }
/* The file "preloading" is there from the beginning until the cores are up. Left behind twice, they never came up: the next menus go without */
static void pre_up(void) { sceIoRemove(DIR "preloading"); PRE_SET(up, 1); }
static void pre_begin(void) {
    if (!g_set.lot || !g_set.preload || g_pre.on) return; const double t = now_ms(); { SceIoStat st; if (sceIoGetstat(DIR "loading", &st) >= 0) { say("preload: not this time, the last loading stopped"); return; } }
    int n = 0; FILE* f = fopen(DIR "preloading", "r"); if (f) { if (fscanf(f, "%d", &n) != 1) n = 0; fclose(f); } if (n >= 2) { say("preload: not this time, it stopped twice"); sceIoRemove(DIR "preloading"); return; }
    memory_say("before the cores"); if (heap_free() < g_lot_least + ((RX_VITA_HEAP_MB + 9u) << 20)) { say("preload: only %u KB of the heap free", (unsigned)(heap_free() >> 10)); return; }
    if (!lot_room()) return; if (!rx_mem_init()) { say("preload: no memory for the core"); lot_room_free(); return; }
    if ((f = fopen(DIR "preloading", "w"))) { fprintf(f, "%d\n", n + 1); fclose(f); }
    __asm__ volatile("vmrs %0, fpscr" : "=r"(g_fpscr)); g_pre.on = g_lot.on = 1; pthread_attr_t at; pthread_attr_init(&at);
    pthread_attr_setstacksize(&at, 1 << 20); int bad = pthread_create(&g_pre.event, &at, game, NULL); pthread_attr_setstacksize(&at, 512 << 10); if (!bad) bad = pthread_create(&g_pre.lot, &at, lot_game, NULL);
    pthread_attr_setstacksize(&at, 256 << 10); if (!bad) bad = pthread_create(&g_pre.art, &at, pre_art, NULL); if (bad) g_pre.failed = 1; memory_say("with the cores"); say("preload: begun in %.0f ms", now_ms() - t);
}
extern char app_data_first[64], app_data_last[64], app_bss_first[64], app_bss_last[64]; static char* g_fresh; /* the variables as they were at the start */ static char g_soft_said[200];
static void soft_first(void) { const size_t n = app_data_last - app_data_first; if ((g_fresh = __real__malloc_r(_REENT, n))) memcpy(g_fresh, app_data_first, n); }
typedef struct { char *at; size_t n; } held;
#define K1(v) {(char*)&v, sizeof v}
static int held_order(const void* a, const void* b) { return ((const held*)a)->at < ((const held*)b)->at ? -1 : 1; }
static __attribute__((noinline)) void begin_anew(char* first, char* last, const char* from) {
    held k[] = {K1(g_pre), K1(g_lot), K1(g_lot_error), K1(g_fresh), K1(g_soft_said), K1(g_again), K1(g_fpscr), K1(g_failed), K1(g_lotter_id), K1(g_loader_id), K1(g_lot_up), K1(g_lot_go), K1(g_resizers), K1(g_short), K1(g_nshort), K1(g_held), K1(g_held_art), K1(g_guard_hits), K1(g_lot_least), K1(g_slow_card), K1(g_reads), K1(g_read_bytes),
        K1(g_files), K1(g_files_most), K1(g_files_refused), K1(g_files_max), K1(g_say_lock), K1(g_font), K1(g_ctx), K1(g_vtex), K1(g_vcol), K1(g_vcol2), K1(g_wtex), K1(g_wcol), K1(g_tint), K1(g_fsolid), K1(g_fcut), K1(g_fadd), K1(g_flight), K1(g_fshade), K1(g_fmore), K1(g_fless)};
    const int n = sizeof k / sizeof *k; qsort(k, n, sizeof *k, held_order); char* at = first;
    for (int i = 0; i <= n; i++) { if (i < n && (k[i].at < first || k[i].at >= last)) continue; char* to = i < n ? k[i].at : last; if (to > at) { if (from) memcpy(at, from + (at - first), to - at); else memset(at, 0, to - at); } if (i < n) at = to + k[i].n; }
}
static void (*volatile g_anew)(char*, char*, const char*) = begin_anew;
/* 1: the race goes on in this same start of the program */
static int soft_race(void) {
    if (!g_pre.on || g_pre.used || !g_fresh || !g_set.lot) return 0;
    while (!PRE_GET(art_done) && !PRE_GET(failed) && !g_failed) { begin_picture(); ui_loading(); vita2d_end_drawing(); vita2d_swap_buffers(); g_frame++; sceKernelDelayThread(30000); }
    if (PRE_GET(failed) || !g_pre.art_ok || g_failed || LOT_GET(failed)) { say("preload: failed, the race starts anew"); return 0; }
    pthread_join(g_pre.art, NULL); sfx_menu_music(0); show_end(); vita2d_wait_rendering_done(); vita2d_wait_rendering_done(); const double t = now_ms(); say("preload: the race follows after %.1f s, the cores %s", t / 1000, PRE_GET(up) ? "are up" : "still start"); int pieces, files, blocks = g_nblocks;
    say_lock(); if (g_log) fclose(g_log); g_log = NULL; const unsigned freed = soft_end(&pieces, &files); while (g_nblocks) { g_nblocks--; sceGxmUnmapMemory(g_block[g_nblocks].base); sceKernelFreeMemBlock(g_block[g_nblocks].id); }
    g_pre.used = 1; g_anew(app_data_first, app_data_last, g_fresh); g_anew(app_bss_first, app_bss_last, NULL); g_log_name = DIR "view.txt"; sceIoRemove(DIR "view-before.txt"); sceIoRename(DIR "view.txt", DIR "view-before.txt");
    snprintf(g_soft_said, sizeof g_soft_said, "after the menus: %u KB of the heap back in %d pieces, %d files, %d blocks of pictures, %.0f ms", freed >> 10, pieces, files, blocks, now_ms() - t); say_unlock(); return 1;
}
