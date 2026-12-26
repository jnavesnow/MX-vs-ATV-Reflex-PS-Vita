/* The packed and unpacked bytes of one resource while a track loads: up to 30 MB for a moment (tools/bigread.c). On a thread that sets
 * rx_vita_spare they come from the far end of the game's heap as long as its own end is 64 MB away, and are wiped after; else from malloc. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
extern _Thread_local int rx_vita_spare; extern uint32_t rx_vita_lent; /* bytes lent out at the moment */ extern unsigned rx_vita_unlent; /* largest that had to come from malloc on such a thread */
uint32_t rx_heap_top(void); void* rx_vita_big(size_t n); void* rx_vita_big_grow(void* p, size_t used, size_t n); void rx_vita_big_free(void* p);
#ifdef __cplusplus
}
#endif
