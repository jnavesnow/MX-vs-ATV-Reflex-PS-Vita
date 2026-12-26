/* Only in the checked build (tools/checked.sh): says once for every line that reads at an address the hardware may refuse or past an array, and how much of its stack each thread has used at most. The emulator forgives both. */
#include <psp2/kernel/clib.h>
#include <psp2/kernel/threadmgr.h>
#include <stdint.h>
#include <string.h>
typedef struct { const char* file; uint32_t line, col; } place;
static void once(place* p, const char* what, unsigned a, unsigned b) { const uint32_t l = __atomic_exchange_n(&p->line, 0, __ATOMIC_ACQ_REL); if (l) sceClibPrintf("CHECKED %s %s:%u:%u %u %x\n", what, p->file, (unsigned)l, (unsigned)p->col, a, b); }
typedef struct { place at; void* type; uint8_t log_align, kind; } mismatch;
void __ubsan_handle_type_mismatch_v1(mismatch* d, uintptr_t p) { once(&d->at, p ? "unaligned" : "null", 1u << d->log_align, p); }
typedef struct { place at; void *array, *index; } bounds;
void __ubsan_handle_out_of_bounds(bounds* d, uintptr_t i) { once(&d->at, "past array", i, 0); }
#define N 48
static struct { SceUID id; SceKernelThreadEntry f; uint32_t size; uint32_t *lo, *hi; char name[32]; } T[N]; static int n;
extern SceUID __real_sceKernelCreateThread(const char*, SceKernelThreadEntry, int, SceSize, SceUInt, int, const SceKernelThreadOptParam*);
static __attribute__((noinline)) void paint(int k) { uint32_t here; uint32_t* hi = (uint32_t*)(((uintptr_t)&here & ~63u) - 256); uint32_t* lo = (uint32_t*)(((uintptr_t)&here & ~63u) - T[k].size + 1024); for (uint32_t* p = lo; p < hi; p++) *p = 0xc5c5c5c5; T[k].hi = hi; __atomic_store_n(&T[k].lo, lo, __ATOMIC_RELEASE); }
static int enter(SceSize a, void* p) { const SceUID me = sceKernelGetThreadId(); int k = 0; for (;; sceKernelDelayThread(200)) { for (k = 0; k < N && T[k].id != me; k++); if (k < N) break; } paint(k); const int r = T[k].f(a, p); T[k].lo = NULL; return r; }
SceUID __wrap_sceKernelCreateThread(const char* name, SceKernelThreadEntry f, int prio, SceSize size, SceUInt attr, int cpu, const SceKernelThreadOptParam* o) {
    const int k = __atomic_fetch_add(&n, 1, __ATOMIC_ACQ_REL) % N; T[k].id = 0; T[k].lo = NULL; T[k].f = f; T[k].size = size; strncpy(T[k].name, name ? name : "?", 31);
    const SceUID id = __real_sceKernelCreateThread(name, enter, prio, size, attr, cpu, o); if (id >= 0) __atomic_store_n(&T[k].id, id, __ATOMIC_RELEASE); return id;
}
static int watch(SceSize a, void* p) { static uint32_t told[N]; for (;; sceKernelDelayThread(3000000)) for (int k = 0; k < N; k++) { uint32_t* q = __atomic_load_n(&T[k].lo, __ATOMIC_ACQUIRE); if (!q) { told[k] = 0; continue; } while (q < T[k].hi && T[k].lo && *q == 0xc5c5c5c5) q++; if (!T[k].lo) continue; const uint32_t used = T[k].size - 1024 - (uint32_t)((uint8_t*)q - (uint8_t*)T[k].lo); if (used > told[k]) { told[k] = used; sceClibPrintf("CHECKED stack %s: %u of %u%s\n", T[k].name, (unsigned)used, (unsigned)T[k].size, used > T[k].size / 4 * 3 ? " TIGHT" : ""); } } return 0; }
/* pthreads leave this way, and their stacks go with them */
extern int __real_sceKernelExitThread(int), __real_sceKernelExitDeleteThread(int); static void leave(void) { const SceUID me = sceKernelGetThreadId(); for (int k = 0; k < N; k++) if (T[k].id == me) __atomic_store_n(&T[k].lo, NULL, __ATOMIC_RELEASE), T[k].id = 0; sceKernelDelayThread(20000); }
int __wrap_sceKernelExitThread(int r) { leave(); return __real_sceKernelExitThread(r); }
int __wrap_sceKernelExitDeleteThread(int r) { leave(); return __real_sceKernelExitDeleteThread(r); }
void checked_main(void) { SceKernelThreadInfo i; memset(&i, 0, sizeof i); i.size = sizeof i; const int k = __atomic_fetch_add(&n, 1, __ATOMIC_ACQ_REL) % N; if (sceKernelGetThreadInfo(sceKernelGetThreadId(), &i) >= 0 && i.stack && i.stackSize) { uint32_t here; T[k].size = i.stackSize - ((uint8_t*)i.stack + i.stackSize - (uint8_t*)&here); strcpy(T[k].name, "main"); T[k].id = sceKernelGetThreadId(); paint(k); sceClibPrintf("CHECKED main stack %u\n", (unsigned)i.stackSize); } else sceClibPrintf("CHECKED main stack unknown\n"); const SceUID w = __real_sceKernelCreateThread("watch", watch, 0x10000100 + 20, 0x2000, 0, 0, NULL); sceKernelStartThread(w, 0, NULL); }
