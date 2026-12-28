/* ---- the memory limit: nothing may take the last of the memory. While loading, the track's pictures shrink until a reserve is left (art_halve). While riding, some is held back: it is given up the moment
 * something cannot be had, and what the race can do without goes, least important first: the replay's recording, then the drawn rivals from the last one on (they are still placed) ---- */
#define HEAP_HELD (3u << 20)
#define HEAP_LIMIT (4u << 20) /* below this much free something goes */
static int g_ways_gate = -1, g_heap_left, g_jitter; /* g_jitter: testing, threads meet in another order every time */ static double g_guard_said; uint32_t rx_heap_top(void); /* g_heap_left: testing, so many KB of the heap are left once all is loaded */
static struct { uint32_t n, by, arena, used; SceUID thread; } g_short[8]; static volatile int g_nshort; /* what could not be had */
#include "soft_call.h"
/* Not _Thread_local: in this program that is one variable for all threads (libgcc takes a program without pthread_cancel for one without threads), and true ones are made with calloc, which is in here. */
static volatile SceUID g_lotter_id, g_loader_id;
static int is_thread(SceUID t) { return t && t == sceKernelGetThreadId(); }
#define g_lotter is_thread(g_lotter_id) /* this is the lot's thread */
#define g_loader is_thread(g_loader_id) /* this is the thread that loads the event */
static uint32_t g_lot_least = 48u << 20; /* so much of the heap has to be free for the lot to begin */
static volatile int g_lot_up, g_lot_go;
static void* g_held; static SceUID g_held_art = -1; static void* g_held_art_at; static int g_guard_on; static volatile int g_guard_hits, g_drop_replay;
extern void* __real__malloc_r(struct _reent*, size_t);
extern void* __real__realloc_r(struct _reent*, void*, size_t); /* the threads that are in one of the heap's calls that itself asks for memory: the heap is locked then */
static volatile SceUID g_resizers[8];
static int resizing_begin(void) { const SceUID me = sceKernelGetThreadId(); for (;;) { for (int i = 0; i < 8; i++) { SceUID none = 0; if (!g_resizers[i] && __atomic_compare_exchange_n(&g_resizers[i], &none, me, 0, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED)) return i; } sceKernelDelayThread(100); } }
static void resizing_end(int i) { __atomic_store_n(&g_resizers[i], 0, __ATOMIC_RELEASE); }
static int resizing(void) { const SceUID me = sceKernelGetThreadId(); for (int i = 0; i < 8; i++) if (g_resizers[i] == me) return 1; return 0; }
/* While the practice lot is up the reserve goes first: without it most events fit beside the lot. It is taken again once the lot is gone (guard_again) */
static int reserve_gives(void) { if (!__atomic_load_n(&g_lot_up, __ATOMIC_ACQUIRE)) return 0; void* held = __atomic_exchange_n(&g_held, NULL, __ATOMIC_ACQ_REL); if (!held) return 0; free(held); return 1; }
static void guard_again(void) { if (g_set.limit && !g_held) g_held = malloc(HEAP_HELD); }
/* The event cannot load beside the practice lot: that goes (app/lot.inc), then again. The event's thread does so for small ones too: without it the whole race is given up */
static int lot_gives_way(void) {
    if (!g_loader || !__atomic_load_n(&g_lot_up, __ATOMIC_ACQUIRE)) return 0; __atomic_store_n(&g_lot_go, 1, __ATOMIC_RELEASE);
    int k = 0; while (k++ < 10000 && __atomic_load_n(&g_lot_up, __ATOMIC_ACQUIRE)) sceKernelDelayThread(1000); return 1;
}
#define RESIZING(call) const int nested = resizing(); int at = resizing_begin(); void* p = call; resizing_end(at); if (p) return soft_had(p); if (nested || (n < 64u << 10 && !g_loader)) return p; if (reserve_gives()) { at = resizing_begin(); p = call; resizing_end(at); if (p) return p; } if (!lot_gives_way()) return p; at = resizing_begin(); p = call; resizing_end(at); return p;
void* __wrap__realloc_r(struct _reent* r, void* was, size_t n) { soft_gone(was); RESIZING(__real__realloc_r(r, was, n)) }
extern void* __real__calloc_r(struct _reent*, size_t, size_t); void* __wrap__calloc_r(struct _reent* r, size_t k, size_t each) { const size_t n = k * each; RESIZING(__real__calloc_r(r, k, each)) }
extern void* __real__memalign_r(struct _reent*, size_t, size_t); void* __wrap__memalign_r(struct _reent* r, size_t to, size_t n) { RESIZING(__real__memalign_r(r, to, n)) }
void* __wrap__malloc_r(struct _reent* r, size_t n) { /* everything the heap gives goes through here, the core's and zlib's too */
    if (g_jitter) { static unsigned x = 1; x = x * 1103515245 + 12345; if (!(x >> 16 & 31)) sceKernelDelayThread(x >> 8 & g_jitter); }
    void* p = __real__malloc_r(r, n); if (p) return soft_had(p); { const int k = __atomic_fetch_add(&g_nshort, 1, __ATOMIC_ACQ_REL) & 7; g_short[k].n = n; g_short[k].by = (uint32_t)__builtin_return_address(0); g_short[k].thread = sceKernelGetThreadId(); g_short[k].arena = mallinfo().arena; g_short[k].used = mallinfo().uordblks; } if (n > 64u << 20) return p;
    const int inside = resizing(); if (!inside && reserve_gives() && (p = __real__malloc_r(r, n))) return p;
    if (!inside && (n >= 64u << 10 || g_loader) && lot_gives_way() && (p = __real__malloc_r(r, n))) return p;
    if (inside && g_loader) return NULL; /* the call around this one sees to it (RESIZING) */
    if (__atomic_load_n(&g_lot_up, __ATOMIC_ACQUIRE)) __atomic_store_n(&g_lot_go, 1, __ATOMIC_RELEASE); /* whoever was refused */
    if (n > HEAP_HELD) return NULL; void* held = __atomic_exchange_n(&g_held, NULL, __ATOMIC_ACQ_REL); if (!held) return NULL; free(held); __atomic_fetch_add(&g_guard_hits, 1, __ATOMIC_ACQ_REL); return __real__malloc_r(r, n);
}
static int g_slow_card; /* testing: so many us more for every read of the event's thread (the file "slowcard"), to stand in for a real Vita's minute of loading */
static volatile uint32_t g_reads, g_read_bytes; extern _ssize_t __real__read_r(struct _reent*, int, void*, size_t); _ssize_t __wrap__read_r(struct _reent* r, int f, void* p, size_t n) { g_reads++; g_read_bytes += n; if (g_loader && g_slow_card) sceKernelDelayThread(g_slow_card); return __real__read_r(r, f, p, n); }
static uint32_t heap_free(void) { return (uint32_t)_newlib_heap_size_user - mallinfo().uordblks; }
static int guard_art_release(void) { const SceUID id = __atomic_exchange_n(&g_held_art, -1, __ATOMIC_ACQ_REL); if (id < 0) return 0; sceKernelFreeMemBlock(id); __atomic_fetch_add(&g_guard_hits, 1, __ATOMIC_ACQ_REL); return 1; }
/* The file "loading" is there while a race loads, with a count and the version. Left behind once, the game may just have been closed: the next loading is as ever. Left behind twice, or after a loading
 * that is known to have failed (guard_failed), the next goes without the practice lot, the one after that also without drawn rivals and with smaller pictures. While the lot only waits for "Begin Event" it is gone */
#define LOADING_OF 24 /* what stopped an earlier version does not count */
static int g_fell;
static int loading_left(void) { int n = 0, of = 0; FILE* f = fopen(DIR "loading", "r"); if (!f) return 0; if (fscanf(f, "%d %d", &n, &of) != 2 || of != LOADING_OF || n < 0) n = 0; fclose(f); return n; }
static void loading_mark(int n) { FILE* f = n ? fopen(DIR "loading", "w") : NULL; if (f) { fprintf(f, "%d %d\n", n, LOADING_OF); fclose(f); } else if (!n) sceIoRemove(DIR "loading"); }
static void guard_loading(void) {
    const int n = loading_left(); g_fell = n > 1 && g_set.limit ? n - 1 : 0; if (n) say("the last loading did not end (%d)%s%s", n, g_fell ? ": without the practice lot" : "", g_fell > 1 ? ", drawn rivals and large pictures" : "");
    loading_mark(n + 1); if (g_set.limit) g_held = malloc(HEAP_HELD);
}
static void guard_failed(void) { loading_mark(g_fell + 2); }
static void guard_start(void) { /* once all is loaded */
    loading_mark(0); if (!g_set.limit) return; g_guard_on = 1; if (!g_held && heap_free() > HEAP_LIMIT + HEAP_HELD) g_held = malloc(HEAP_HELD);
    g_held_art = sceKernelAllocMemBlock("held", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, 2u << 20, NULL); if (g_held_art < 0) g_held_art = sceKernelAllocMemBlock("held", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE, 2u << 20, NULL);
    say("memory limit: %s of the heap and %s of the graphics memory held back", g_held ? "3 MB" : "nothing", g_held_art >= 0 ? "2 MB" : "nothing");
}
/* ---- open files: a real Vita refuses a program its 65th or so (the emulator never does), which the core takes for a missing file. How many are open, and the most there were, go into the log;
 * testing: a file "files" with a number refuses here from that many on, as the Vita does ---- */
static volatile int g_files, g_files_most, g_files_refused, g_files_max;
static int file_more(void) { const int n = __atomic_add_fetch(&g_files, 1, __ATOMIC_ACQ_REL); if (g_files_max && n > g_files_max) { __atomic_sub_fetch(&g_files, 1, __ATOMIC_ACQ_REL); __atomic_add_fetch(&g_files_refused, 1, __ATOMIC_ACQ_REL); return 0; } if (n > g_files_most) g_files_most = n; return 1; }
static SceUID file_got(SceUID f) { if (f < 0) { __atomic_sub_fetch(&g_files, 1, __ATOMIC_ACQ_REL); if (f == (SceUID)0x80010018) __atomic_add_fetch(&g_files_refused, 1, __ATOMIC_ACQ_REL); } return f; } /* 0x80010018: too many */
static int file_closed(int r) { if (r >= 0) __atomic_sub_fetch(&g_files, 1, __ATOMIC_ACQ_REL); return r; }
extern SceUID __real_sceIoOpen(const char*, int, SceMode), __real_sceIoDopen(const char*); extern int __real_sceIoClose(SceUID), __real_sceIoDclose(SceUID);
SceUID __wrap_sceIoOpen(const char* p, int how, SceMode m) { return file_more() ? file_got(__real_sceIoOpen(p, how, m)) : (SceUID)0x80010018; }
SceUID __wrap_sceIoDopen(const char* p) { return file_more() ? file_got(__real_sceIoDopen(p)) : (SceUID)0x80010018; }
int __wrap_sceIoClose(SceUID f) { return file_closed(__real_sceIoClose(f)); }
int __wrap_sceIoDclose(SceUID f) { return file_closed(__real_sceIoDclose(f)); }
static int g_chase; /* testing: ride into the other player (the file "ram") */ static int g_starve; /* testing: the network stands still for so many seconds of the lot, as it did on a real Vita */ extern volatile int net_starve;
static void files_limit(void) { FILE* f = fopen(DIR "files", "r"); int n = 0; if (f) { if (fscanf(f, "%d", &n) != 1) n = 0; fclose(f); g_files_max = n; } if ((f = fopen(DIR "ram", "r"))) { g_chase = 1; fclose(f); } if ((f = fopen(DIR "starve", "r"))) { if (fscanf(f, "%d", &g_starve) != 1) g_starve = 0; fclose(f); } if ((f = fopen(DIR "slowcard", "r"))) { if (fscanf(f, "%d", &g_slow_card) != 1) g_slow_card = 0; fclose(f); } }
static void files_say(const char* when) { say("files open %s: %d, at most %d%s; %d refused", when, g_files, g_files_most, g_files_max ? " (limited)" : "", g_files_refused); }
