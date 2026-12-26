/* once a second while riding, on the drawing side (app/guard.inc) */
static void guard_watch(void) {
    static double at; static uint32_t least = ~0u, told; static int gone = -1, gate = -1; const double now = now_ms();
    if (g_ways_gate != gate) { gate = g_ways_gate; if (gate >= 0) say("waypoint %d passed; heap free %u KB", gate + 1, (unsigned)(heap_free() >> 10)); }
    { static int said; for (; said < g_nshort; said++) if (said < 8) say("memory: %u KB could not be had (by %#x, thread %#x; heap grown to %u KB, %u used)", (unsigned)(g_short[said & 7].n >> 10), (unsigned)g_short[said & 7].by, (unsigned)g_short[said & 7].thread, (unsigned)(g_short[said & 7].arena >> 10), (unsigned)(g_short[said & 7].used >> 10)); }
    if (now - at < 1000) return; at = now; const uint32_t have = heap_free(); if (have < least) least = have;
    if (now - g_guard_said > 10000) { SceKernelFreeMemorySizeInfo m; memset(&m, 0, sizeof m); m.size = sizeof m; sceKernelGetFreeMemorySize(&m); g_guard_said = now; say("   memory: heap free %u KB (least %u), main %d, video %d, apart %d KB; the game's own %u of %u MB", (unsigned)(have >> 10), (unsigned)(least >> 10), m.size_user >> 10, m.size_cdram >> 10, m.size_phycont >> 10, (unsigned)((rx_heap_top() - RX_VITA_HEAP_LO) >> 20), (unsigned)RX_VITA_HEAP_MB); }
    if (g_heap_left && now > 20000) { const uint32_t to = g_heap_left << 10; int n = 0; g_heap_left = 0; while (to == 1024 ? !g_guard_hits : heap_free() > to + 70000) { void* p = malloc(65536); if (!p || !memset(p, 1, 65536)) break; n++; } say("testing: %d KB of the heap taken, %u left", n * 64, (unsigned)(heap_free() >> 10)); }
    if (!g_guard_on) return;
    if (gone >= 0) { for (int k = 0; k < 2; k++) { ai_part* p = &A.v[gone].part[k]; free(p->q); free(p->at); p->q = NULL; p->at = NULL; } gone = -1; return; } /* a second later: the reader is done with it */
    if (have >= HEAP_LIMIT) { if (!g_held && have > HEAP_LIMIT + 2 * HEAP_HELD) g_held = malloc(HEAP_HELD); return; }
    if (RP.on == 1 && !g_drop_replay) { say("memory limit: %u KB of the heap left: no replay of this race", (unsigned)(have >> 10)); g_drop_replay = 1; return; }
    if (have >= HEAP_LIMIT / 2) return; /* a rival is only 110 KB: at the very last */
    if (!g_online && A.n > 0 && RP.on != 2) { gone = --A.n; say("memory limit: %u KB of the heap left: rider %d is not drawn any more", (unsigned)(have >> 10), gone); return; }
    if (told++ < 3) say("memory limit: %u KB of the heap left and nothing more to give up", (unsigned)(have >> 10));
}
