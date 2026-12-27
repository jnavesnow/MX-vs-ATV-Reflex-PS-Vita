/* app/soft.h: the list of what the menus hold. It lies outside of what begins anew. */
#define SOFT_ITSELF
#include "soft.h"
#include <reent.h>
#include <psp2/kernel/threadmgr.h>
#define ROOM 131072u /* a power of 2 */
int soft_on; static void* g_has[ROOM]; static int g_n; static FILE* g_files_open[32]; static volatile int g_lock; static SceUID g_who, g_too; static volatile int g_deep;
static void lock(void) { while (__atomic_exchange_n(&g_lock, 1, __ATOMIC_ACQUIRE)) sceKernelDelayThread(50); }
static void unlock(void) { __atomic_store_n(&g_lock, 0, __ATOMIC_RELEASE); }
static unsigned slot(const void* p) { return ((unsigned)p >> 3) * 2654435761u >> 15 & (ROOM - 1); }
static void add(void* p) { if (!p || !soft_on) return; const SceUID me = sceKernelGetThreadId(); if (me != g_who && me != g_too) return; lock(); if (g_n < (int)(ROOM * 3 / 4)) { unsigned k = slot(p); while (g_has[k] && g_has[k] != p) k = (k + 1) & (ROOM - 1); if (!g_has[k]) g_has[k] = p, g_n++; } unlock(); }
void soft_gone(void* p) { /* whoever frees it */
    if (!p || !g_n) return; lock(); unsigned k = slot(p); while (g_has[k] && g_has[k] != p) k = (k + 1) & (ROOM - 1);
    if (g_has[k]) { g_has[k] = NULL; g_n--; for (unsigned j = (k + 1) & (ROOM - 1); g_has[j]; j = (j + 1) & (ROOM - 1)) { void* q = g_has[j]; g_has[j] = NULL; unsigned m = slot(q); while (g_has[m]) m = (m + 1) & (ROOM - 1); g_has[m] = q; } } unlock();
}
void* soft_had(void* p) { if (g_deep && sceKernelGetThreadId() == g_who) add(p); return p; }
void soft_too(int thread) { g_too = thread; }
/* the core's own reader, whose many small blocks nobody else notes */
extern struct fmt_bxml* fmt_bxml_parse(const void* data, size_t size); struct fmt_bxml* soft_bxml_parse(const void* data, size_t size) { if (sceKernelGetThreadId() != g_who) return fmt_bxml_parse(data, size); g_deep = 1; struct fmt_bxml* d = fmt_bxml_parse(data, size); g_deep = 0; return d; }
void* soft_malloc(size_t n) { void* p = malloc(n); add(p); return p; }
void* soft_calloc(size_t k, size_t n) { void* p = calloc(k, n); add(p); return p; }
void* soft_realloc(void* p, size_t n) { void* q = realloc(p, n); if (q) add(q); return q; }
char* soft_strdup(const char* s) { char* p = strdup(s); add(p); return p; }
FILE* soft_fopen(const char* p, const char* how) { FILE* f = fopen(p, how); const SceUID me = sceKernelGetThreadId(); if (f && soft_on && (me == g_who || me == g_too)) for (int i = 0; i < 32; i++) if (!g_files_open[i]) { g_files_open[i] = f; break; } return f; }
int soft_fclose(FILE* f) { for (int i = 0; i < 32; i++) if (g_files_open[i] == f) g_files_open[i] = NULL; return fclose(f); }
extern void __real__free_r(struct _reent*, void*); void __wrap__free_r(struct _reent* r, void* p) { soft_gone(p); __real__free_r(r, p); }
void soft_begin(void) { g_who = sceKernelGetThreadId(); soft_on = 1; }
/* everything back; how many bytes that were */
unsigned soft_end(int* pieces, int* files) {
    soft_on = 0; *pieces = *files = 0; for (int i = 0; i < 32; i++) if (g_files_open[i]) { fclose(g_files_open[i]); g_files_open[i] = NULL; ++*files; }
    const unsigned was = mallinfo().uordblks; for (unsigned k = 0; k < ROOM; k++) if (g_has[k]) { void* p = g_has[k]; g_has[k] = NULL; g_n--; __real__free_r(_REENT, p); ++*pieces; } return was - mallinfo().uordblks;
}
