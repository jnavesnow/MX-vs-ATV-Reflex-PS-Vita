/* The second core's memory: it rides the practice lot while the first loads the event. Both start up with the same calls, so the first 59 MB
 * of their heaps are the same to the byte; most of it is never written again by either (lot_pieces.h, from tools/trapmap.sh: every track's
 * loading and every kind of vehicle on the lot). Those pieces it reads from the event's core; the others it has of its own.
 *   lot_borrow(at)   where it starts up: 64 MB of the event's heap that the event's loading only reaches later
 *   lot_settle()     both have started up and neither goes on: keeps what it needs, gives the 64 MB back
 *   lot_give_back()  after the session is closed */
#include "rx_mem.h"
#include "rx_vita_lot.h"
#include "rx_vita_big.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lot_pieces.h"

int rx_vita_skip_pixels;
int rx_vita_keep_pixels(const char* name) { return rx_vita_pixels_read(name); }
#define PIECE 0x10000u
#define HEAP_PIECES (RX_VITA_HEAP_MB << 4)
#define START_PIECES 1024 /* 64 MB */
uintptr_t rx_vita_page[1u << 16];
static uint8_t g_sink[(256u << 10) + 16];
/* image, CRT data, stack: what the lot uses of them (tools/memtest.sh with MAP=1), with a piece or more to spare; a write beside it shows up as stray */
static const struct { uint32_t lo, size; } SMALL[] = {{0x00900000u, 0x00560000u}, {0x78470000u, 0x00030000u}, {0x784f0000u, 0x00050000u}, {0x785a0000u, 0x00030000u}, {0x7fec0000u, 0x00140000u}};
#define NSMALL ((int)(sizeof SMALL / sizeof *SMALL))
static uint8_t *g_small[8], *g_start, *g_own[64]; static int g_nown;
static void* (*g_take)(uint32_t); static void (*g_drop)(void*); static uint8_t* (*g_theirs)(uint32_t);

uint32_t rx_vita_stray_bytes(void) { uint32_t n = 0; for (size_t i = 0; i < sizeof g_sink; i++) n += g_sink[i] != 0; return n; }
static void map(uint32_t at, uint32_t size, uint8_t* host) { for (uint32_t o = 0; o < size; o += PIECE) rx_vita_page[(at + o) >> 16] = (uintptr_t)host - at; }
static void unmap_all(void) { for (uint32_t p = 0; p < 1u << 16; p++) rx_vita_page[p] = (uintptr_t)g_sink - ((uintptr_t)p << 16); }
void lot_borrow(uint8_t* at, uint8_t* (*theirs)(uint32_t), void* (*take)(uint32_t), void (*drop)(void*)) { g_start = at; g_theirs = theirs; g_take = take; g_drop = drop; }

int rx_mem_init(void) {
    if (rx_base) return 1;
    unmap_all(); memset(g_sink, 0, sizeof g_sink);
    for (int i = 0; i < NSMALL; i++) { if (!(g_small[i] = calloc(1, SMALL[i].size))) { rx_mem_shutdown(); return 0; } map(SMALL[i].lo, SMALL[i].size, g_small[i]); }
    map(RX_VITA_HEAP_LO, START_PIECES * PIECE, g_start);
    rx_base = g_small[0]; return 1;
}
int lot_settle(lot_facts* f) {
    static uint8_t own[HEAP_PIECES]; static uint32_t tails[HEAP_PIECES + 1]; memset(own, 0, sizeof own); for (unsigned k = 0; k <= HEAP_PIECES; k++) tails[k] = PIECE; memset(f, 0, sizeof *f);
    for (unsigned r = 0; r < sizeof LOT_OWN / sizeof *LOT_OWN; r++) { for (int k = LOT_OWN[r][0]; k < LOT_OWN[r][1]; k++) own[k] = 1; tails[LOT_OWN[r][1]] = LOT_OWN[r][2]; }
    for (int k = LOT_TOP; k < (int)HEAP_PIECES; k++) own[k] = 1; /* what it adds itself */
    for (int k = 0; k < LOT_TOP; k++) if (!own[k] && !(k >= LOT_RUTS_FROM && k < LOT_RUTS_TO) && memcmp(g_theirs(RX_VITA_HEAP_LO + k * PIECE), g_start + k * PIECE, PIECE)) own[k] = 1, f->unlike++;
    for (int k = 0; k < (int)HEAP_PIECES;) {
        int e = k; while (e < (int)HEAP_PIECES && own[e] == own[k]) e++;
        const uint32_t at = RX_VITA_HEAP_LO + k * PIECE, size = (e - k) * PIECE;
        if (!own[k]) map(at, size, g_theirs(at));
        else {
            /* a block that begins in here may end in the next piece, which nobody changes: a copy of that too */
            const uint32_t tail = e < (int)HEAP_PIECES ? tails[e] : 0; uint8_t* m = g_nown < 64 ? g_take(size + tail) : NULL; if (!m) return 0;
            g_own[g_nown++] = m; const uint32_t have = (uint32_t)k * PIECE >= START_PIECES * PIECE ? 0 : START_PIECES * PIECE - k * PIECE, n = size + tail < have ? size + tail : have;
            memcpy(m, g_start + k * PIECE, n); memset(m + n, 0, size + tail - n); map(at, size, m); f->bytes += size + tail; f->runs++;
        }
        k = e;
    }
    memset(g_start, 0, START_PIECES * PIECE); g_start = NULL; return 1;
}
void rx_mem_shutdown(void) {
    for (int i = 0; i < NSMALL; i++) { free(g_small[i]); g_small[i] = NULL; }
    while (g_nown) g_drop(g_own[--g_nown]);
    unmap_all(); rx_base = NULL;
}

_Thread_local int rx_vita_spare; uint32_t rx_vita_lent; /* rx_vita_big.h: nothing to spare here */
void* rx_vita_big(size_t n) { return malloc(n ? n : 1); } void* rx_vita_big_grow(void* p, size_t used, size_t n) { (void)used; return realloc(p, n); } void rx_vita_big_free(void* p) { free(p); }
