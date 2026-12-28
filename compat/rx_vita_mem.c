/* rx_mem_init / rx_mem_shutdown for targets without mmap or a 64-bit address space. */
#include "rx_mem.h"
#include "rx_vita_big.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { uint32_t lo, size; uint8_t* host; } region;

/* Every range the core addresses that ever holds something (tools/memtest.sh, every event): what lies around them reads as zeros.
 * Sizes are MiB multiples. Full size: 0 - 0x01000000, 0x0e000000 + 3 MB (rider_cap.h: seats past 12 riders), 0x7f000000 + 1 MB (worker jobs). */
static region g_regions[] = {
    {0x00900000u, 0x00600000u, NULL},            /* MXReflex.exe image: .rdata / .data / .bss */
    {RX_VITA_HEAP_LO, RX_VITA_HEAP_MB << 20, NULL}, /* game heap (rx_heap.c) */
    {0x78400000u, 0x00200000u, NULL},            /* CRT DLL data */
    {0x7fe00000u, 0x00200000u, NULL},            /* game-thread stack and TEB */
};
#define NREGIONS (sizeof g_regions / sizeof *g_regions)

uintptr_t rx_vita_page[4096];

int rx_vita_skip_pixels;

/* Textures the simulation reads on the CPU: the terrain height map (<track>_DISP, game/build_terrain.c) and, for deformation
 * (game/fx_deform.c), the tyre brush (HFT_Deform_Default) and the softness mask (<track>_DEF). */

int rx_vita_keep_pixels(const char* name) {
#ifdef RX_VITA_ALL_PIXELS
    (void)name;
    return 1;
#else
    return rx_vita_pixels_read(name);
#endif
}

/* Unmapped pages all read this block. The core follows values that only look like pointers, which in the flat 4 GB arena
 * reads untouched zeros. It must stay zero: a nonzero byte means a write went to an unmapped address. */
#ifdef RX_FLAT /* Windows: the addresses are only reserved; a piece nobody mapped is there, and zero, from the first time something looks at it */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#define FLAT_SIZE ((1ull << 32) + 65536)
static uint32_t g_blank[4096]; static volatile LONG g_blanks;
static LONG CALLBACK blank(EXCEPTION_POINTERS* e) {
    const EXCEPTION_RECORD* r = e->ExceptionRecord; if (r->ExceptionCode != EXCEPTION_ACCESS_VIOLATION || r->NumberParameters < 2) return EXCEPTION_CONTINUE_SEARCH;
    const uint64_t at = r->ExceptionInformation[1] - RX_FLAT_AT; if (at >= FLAT_SIZE || !VirtualAlloc((void*)(RX_FLAT_AT + (at & ~65535ull)), 65536, MEM_COMMIT, PAGE_READWRITE)) return EXCEPTION_CONTINUE_SEARCH;
    const LONG k = InterlockedIncrement(&g_blanks) - 1; if (k < 4096) g_blank[k] = (uint32_t)(at >> 16); return EXCEPTION_CONTINUE_EXECUTION;
}
static uint8_t* flat(uint32_t lo, uint32_t size) {
    static int there; if (!there) { if (VirtualAlloc((void*)RX_FLAT_AT, FLAT_SIZE, MEM_RESERVE, PAGE_READWRITE) != (void*)RX_FLAT_AT) return NULL; AddVectoredExceptionHandler(1, blank); there = 1; }
    return VirtualAlloc((void*)(RX_FLAT_AT + lo), size, MEM_COMMIT, PAGE_READWRITE);
}
uint32_t rx_vita_stray_bytes(void) { uint32_t n = 0; for (LONG k = 0; k < g_blanks && k < 4096; k++) { const uint8_t* p = (uint8_t*)RX_FLAT_AT + ((uint64_t)g_blank[k] << 16); for (int i = 0; i < 65536; i++) n += p[i] != 0; } return n; }
static void unmap_all(void) { for (LONG k = 0; k < g_blanks && k < 4096; k++) VirtualFree((uint8_t*)RX_FLAT_AT + ((uint64_t)g_blank[k] << 16), 65536, MEM_DECOMMIT); g_blanks = 0; }
#define calloc(one, size) flat(r->lo, size)
#define free(p) ((p) ? (void)VirtualFree(p, g_regions[i].size, MEM_DECOMMIT) : (void)0)
#else
static uint8_t g_sink[(1u << 20) + 16];

uint32_t rx_vita_stray_bytes(void) {
    uint32_t n = 0;
    for (size_t i = 0; i < sizeof g_sink; i++) n += g_sink[i] != 0;
    return n;
}

static void unmap_all(void) {
    for (uint32_t p = 0; p < 4096; p++) rx_vita_page[p] = (uintptr_t)g_sink - ((uintptr_t)p << 20);
}
#endif

int rx_mem_init(void) {
    if (rx_base) return 1;
    unmap_all();
#ifndef RX_FLAT
    memset(g_sink, 0, sizeof g_sink);
#endif
    for (size_t i = 0; i < NREGIONS; i++) {
        region* r = &g_regions[i];
        r->host = (uint8_t*)calloc(1, r->size);
        if (!r->host) {
            fprintf(stderr, "rxcore: cannot allocate %u MiB for game region %08x\n", (unsigned)(r->size >> 20), (unsigned)r->lo);
            rx_mem_shutdown();
            return 0;
        }
        for (uint32_t off = 0; off < r->size; off += 1u << 20)
            rx_vita_page[(r->lo + off) >> 20] = (uintptr_t)r->host - r->lo;
    }
    rx_base = g_regions[0].host;   /* kept only as the "arena is initialized" flag */
    return 1;
}

uint8_t* rx_vita_range(uint32_t at) { for (size_t i = 0; i < NREGIONS; i++) if (at >= g_regions[i].lo && at - g_regions[i].lo < g_regions[i].size && g_regions[i].host) return g_regions[i].host + (at - g_regions[i].lo); return NULL; } /* for the lot, which borrows what neither writes */

void (*rx_vita_leaving)(void); /* the lot starts up in the heap that goes here: it ends first */
void rx_mem_shutdown(void) {
    if (rx_vita_leaving) rx_vita_leaving();
    for (size_t i = 0; i < NREGIONS; i++) { free(g_regions[i].host); g_regions[i].host = NULL; }
    unmap_all();
    rx_base = NULL;
}
#undef calloc
#undef free

/* ---- rx_vita_big.h ---- */
_Thread_local int rx_vita_spare; uint32_t rx_vita_lent; unsigned rx_vita_unlent; static int g_lent;
#define HEAP_SIZE (RX_VITA_HEAP_MB << 20)
static int lent(const void* p) { const uint8_t* h = g_regions[1].host; return h && (const uint8_t*)p >= h && (const uint8_t*)p < h + HEAP_SIZE; }
void* rx_vita_big(size_t n) {
    if (rx_vita_spare && n >= 1u << 20 && g_regions[1].host) {
        const uint32_t need = ((uint32_t)n + 63) & ~63u; if (rx_heap_top() - RX_VITA_HEAP_LO + (uint64_t)need + rx_vita_lent + (64u << 20) <= HEAP_SIZE) { rx_vita_lent += need; g_lent++; return g_regions[1].host + HEAP_SIZE - rx_vita_lent; }
        if (n > rx_vita_unlent) rx_vita_unlent = n;
    }
    void* p = malloc(n ? n : 1); if (!p) fprintf(stderr, "rxcore: no memory for %u bytes\n", (unsigned)n); return p;
}
void* rx_vita_big_grow(void* p, size_t used, size_t n) { if (!lent(p)) return realloc(p, n); void* q = malloc(n); if (q) { memcpy(q, p, used); rx_vita_big_free(p); } return q; }
void rx_vita_big_free(void* p) { if (!lent(p)) { free(p); return; } if (!--g_lent) { memset(g_regions[1].host + HEAP_SIZE - rx_vita_lent, 0, rx_vita_lent); rx_vita_lent = 0; } }
