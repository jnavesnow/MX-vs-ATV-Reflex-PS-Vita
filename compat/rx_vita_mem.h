/* Segmented replacement for the core's flat 4 GB arena. A game address is translated through a table with one entry per 1 MiB of
 * the 32-bit game address space. Each region is one contiguous host block, so a memcpy/memmove that stays inside a region is valid. */
#pragma once
#include <stdint.h>

#ifndef RX_VITA_HEAP_MB
#define RX_VITA_HEAP_MB 224u
#endif
#define RX_VITA_HEAP_LO 0x10000000u
#define RX_VITA_HEAP_HI (RX_VITA_HEAP_LO + (RX_VITA_HEAP_MB << 20))

/* Asset textures whose pixels only a renderer needs are not stored: their levels point here. The range is unmapped, so reads give
 * zeros and a write shows up in rx_vita_stray_bytes(). */
#define RX_VITA_NO_PIXELS 0x0f000000u
#define RX_VITA_NO_PIXELS_END 0x10000000u

#ifdef __cplusplus
extern "C" {
#endif
extern int rx_vita_skip_pixels;              /* set while such a texture is created */
/* the ground's heights and its ruts: the only textures the core reads the pixels of. The names differ by track (NAT_CO_DISP, FMX_DO_B_disp, NAT_BE_B_DISP01,
 * FR_AL_Def, FR_GI_HFTerrain, NAT_RE_A_HFtrn ...); tools/check.sh compares every event with the full core, so a missed one shows */
static inline int rx_vita_pixels_read(const char* n) {
    char l[128]; int k = 0; for (; n[k] && k < 127; k++) l[k] = (char)(n[k] >= 'A' && n[k] <= 'Z' ? n[k] + 32 : n[k]); l[k] = 0;
    return __builtin_strstr(l, "deform") || __builtin_strstr(l, "_disp") || __builtin_strstr(l, "hft") || __builtin_strstr(l, "softnessmask") || (k > 4 && !__builtin_strcmp(l + k - 4, "_def"));
}
int rx_vita_keep_pixels(const char* name);   /* the terrain deformation reads this texture on the CPU */

#ifdef RX_VITA_LOT
#define RX_VITA_PAGE 16 /* the lot's core: 64 KB pieces, many of them the event's own (rx_vita_lot.c) */
#else
#define RX_VITA_PAGE 20
#endif
/* page[a >> RX_VITA_PAGE] + a = host address. Unmapped pages translate into a zero block (rx_vita_mem.c). */
extern uintptr_t rx_vita_page[1u << (32 - RX_VITA_PAGE)];
uint32_t rx_vita_stray_bytes(void); /* nonzero: something wrote to an unmapped address */
#ifdef RX_FLAT /* a computer: all 4 GB of the game's addresses in one piece at a place that is always the same, so there is nothing to look up (rx_vita_mem.c) */
#define RX_FLAT_AT 0x400000000000ull
static inline uint8_t* rx_host(uint32_t a) { return (uint8_t*)(RX_FLAT_AT + a); }
#else
static inline uint8_t* rx_host(uint32_t a) { return (uint8_t*)(rx_vita_page[a >> RX_VITA_PAGE] + a); }
#endif

uint8_t* rx_vita_range(uint32_t at);
#ifdef __cplusplus
}
#endif
