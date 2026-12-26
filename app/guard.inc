/* ---- the memory limit: nothing may take the last of the memory. While loading, the track's pictures shrink until a reserve is left (art_halve). While riding, some is held back: it is given up the moment
 * something cannot be had, and what the race can do without goes, least important first: the replay's recording, then the drawn rivals from the last one on (they are still placed) ---- */
#define HEAP_HELD (3u << 20)
#define HEAP_LIMIT (4u << 20) /* below this much free something goes */
static int g_ways_gate = -1, g_heap_left, g_jitter; /* g_jitter: testing, threads meet in another order every time */ static double g_guard_said; uint32_t rx_heap_top(void); /* g_heap_left: testing, so many KB of the heap are left once all is loaded */
static struct { uint32_t n, by, arena, used; SceUID thread; } g_short[8]; static volatile int g_nshort; /* what could not be had */
static _Thread_local int g_lotter; /* this is the lot's thread */
static uint32_t g_lot_least = 48u << 20; /* so much of the heap has to be free for the lot to begin */
static _Thread_local int g_loader; static volatile int g_lot_up, g_lot_go; /* g_loader: this is the thread that loads the event */
static void* g_held; static SceUID g_held_art = -1; static void* g_held_art_at; static int g_guard_on; static volatile int g_guard_hits, g_drop_replay;
extern void* __real__malloc_r(struct _reent*, size_t);
extern void* __real__realloc_r(struct _reent*, void*, size_t); static _Thread_local int g_resizing; /* the heap is locked then */
/* While the practice lot is up the reserve goes first: without it most events fit beside the lot. It is taken again once the lot is gone (guard_again) */
static int reserve_gives(void) { if (!__atomic_load_n(&g_lot_up, __ATOMIC_ACQUIRE)) return 0; void* held = __atomic_exchange_n(&g_held, NULL, __ATOMIC_ACQ_REL); if (!held) return 0; free(held); return 1; }
static void guard_again(void) { if (g_set.limit && !g_held) g_held = malloc(HEAP_HELD); }
/* The event cannot load beside the practice lot: that goes (app/lot.inc), then again. Not for small ones: those may be asked for with a lock held, and the reserve is for them */
static int lot_gives_way(void) {
    if (!g_loader || !__atomic_load_n(&g_lot_up, __ATOMIC_ACQUIRE)) return 0; __atomic_store_n(&g_lot_go, 1, __ATOMIC_RELEASE);
    int k = 0; while (k++ < 10000 && __atomic_load_n(&g_lot_up, __ATOMIC_ACQUIRE)) sceKernelDelayThread(1000); return 1;
}
#define RESIZING(call) g_resizing++; void* p = call; g_resizing--; if (p || n < 64u << 10 || g_resizing) return p; if (reserve_gives()) { g_resizing++; p = call; g_resizing--; if (p) return p; } if (!lot_gives_way()) return p; g_resizing++; p = call; g_resizing--; return p;
void* __wrap__realloc_r(struct _reent* r, void* was, size_t n) { RESIZING(__real__realloc_r(r, was, n)) }
extern void* __real__calloc_r(struct _reent*, size_t, size_t); void* __wrap__calloc_r(struct _reent* r, size_t k, size_t each) { const size_t n = k * each; RESIZING(__real__calloc_r(r, k, each)) }
extern void* __real__memalign_r(struct _reent*, size_t, size_t); void* __wrap__memalign_r(struct _reent* r, size_t to, size_t n) { RESIZING(__real__memalign_r(r, to, n)) }
void* __wrap__malloc_r(struct _reent* r, size_t n) { /* everything the heap gives goes through here, the core's and zlib's too */
    if (g_jitter) { static unsigned x = 1; x = x * 1103515245 + 12345; if (!(x >> 16 & 31)) sceKernelDelayThread(x >> 8 & g_jitter); }
    void* p = __real__malloc_r(r, n); if (p) return p; { const int k = __atomic_fetch_add(&g_nshort, 1, __ATOMIC_ACQ_REL) & 7; g_short[k].n = n; g_short[k].by = (uint32_t)__builtin_return_address(0); g_short[k].thread = sceKernelGetThreadId(); g_short[k].arena = mallinfo().arena; g_short[k].used = mallinfo().uordblks; } if (n > 64u << 20) return p;
    if (!g_resizing && reserve_gives() && (p = __real__malloc_r(r, n))) return p;
    if (n >= 64u << 10 && !g_resizing && lot_gives_way() && (p = __real__malloc_r(r, n))) return p;
    if (g_resizing && g_loader && n >= 64u << 10) return NULL; /* the call around this one sees to it (RESIZING) */
    if (__atomic_load_n(&g_lot_up, __ATOMIC_ACQUIRE)) __atomic_store_n(&g_lot_go, 1, __ATOMIC_RELEASE); /* whoever was refused */
    if (n > HEAP_HELD) return NULL; void* held = __atomic_exchange_n(&g_held, NULL, __ATOMIC_ACQ_REL); if (!held) return NULL; free(held); __atomic_fetch_add(&g_guard_hits, 1, __ATOMIC_ACQ_REL); return __real__malloc_r(r, n);
}
static volatile uint32_t g_reads, g_read_bytes; extern _ssize_t __real__read_r(struct _reent*, int, void*, size_t); _ssize_t __wrap__read_r(struct _reent* r, int f, void* p, size_t n) { g_reads++; g_read_bytes += n; return __real__read_r(r, f, p, n); }
static uint32_t heap_free(void) { return (uint32_t)_newlib_heap_size_user - mallinfo().uordblks; }
static int guard_art_release(void) { const SceUID id = __atomic_exchange_n(&g_held_art, -1, __ATOMIC_ACQ_REL); if (id < 0) return 0; sceKernelFreeMemBlock(id); __atomic_fetch_add(&g_guard_hits, 1, __ATOMIC_ACQ_REL); return 1; }
/* A loading that never came to its end leaves the file "loading" with how often: the next goes without the practice lot, the one after that also without drawn rivals and with smaller pictures */
static int g_fell;
static void guard_loading(void) {
    FILE* f = fopen(DIR "loading", "r"); if (f) { if (fscanf(f, "%d", &g_fell) != 1) g_fell = 1; fclose(f); } if (!g_set.limit) g_fell = 0; if (g_fell) say("the last loading stopped (%d): without the practice lot%s", g_fell, g_fell > 1 ? ", drawn rivals and large pictures" : "");
    if ((f = fopen(DIR "loading", "w"))) { fprintf(f, "%d\n", g_fell + 1); fclose(f); } if (g_set.limit) g_held = malloc(HEAP_HELD);
}
static void guard_start(void) { /* once all is loaded */
    sceIoRemove(DIR "loading"); if (!g_set.limit) return; g_guard_on = 1; if (!g_held && heap_free() > HEAP_LIMIT + HEAP_HELD) g_held = malloc(HEAP_HELD);
    g_held_art = sceKernelAllocMemBlock("held", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, 2u << 20, NULL); if (g_held_art < 0) g_held_art = sceKernelAllocMemBlock("held", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE, 2u << 20, NULL);
    say("memory limit: %s of the heap and %s of the graphics memory held back", g_held ? "3 MB" : "nothing", g_held_art >= 0 ? "2 MB" : "nothing");
}
