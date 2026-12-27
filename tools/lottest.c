/* tools/lottest.c: an event loads while the lot is ridden in the second core, as on the Vita. lottest <level> <activity> [vehicle id] ; LOT=0: without the lot, LOT=2: the lot while the event stands still.
 * Prints a hash of the lot's ride and one of the race's after it. Memory of the lot's own ends at an unreadable page. */
#include "rx_api.h"
#include "rx_test_drive.h"
#include "rx_vita_mem.h"
#include "rx_vita_big.h"
#include <unistd.h>
int rx_mem_init(void);
#include "../compat/rx_vita_lot.h"
#include <dlfcn.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
int rx_session_set_vehicle(struct rx_session*, int, int); extern int rx_trim, rx_trim_early;
static struct rx_session* (*l_create)(const char*); static void (*l_destroy)(struct rx_session*); static int (*l_step)(struct rx_session*, float), (*l_state)(struct rx_session*), (*l_input)(struct rx_session*, const void*, const rx_pad*, uint32_t), (*l_bike)(struct rx_session*, rx_bike_state*), (*l_cam)(struct rx_session*, rx_camera*), (*l_vehicle)(struct rx_session*, int, int), (*l_drive)(struct rx_session*, void*), (*l_settle)(lot_facts*); static const char* (*l_error)(struct rx_session*); static uint32_t (*l_stray)(void); static void (*l_borrow)(uint8_t*, uint8_t* (*)(uint32_t), void* (*)(uint32_t), void (*)(void*)); static int *l_trim, *l_trim_early;
#include "rx_replay_api.h"
static uint64_t R; static void confirm(struct rx_session* s) { for (int i = 0; R && i < 16; i++) { rx_replay_request r; memset(&r, 0, sizeof r); r.size = sizeof r; r.version = RX_REPLAY_API_VERSION; if (rx_session_replay_next(s, R, &r) || rx_session_replay_ack(s, R, &r, RX_REPLAY_APPLIED) || rx_session_replay_ack(s, R, &r, RX_REPLAY_PAINTED)) return; } }
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
static struct { uint8_t *base, *at; size_t n; } K[64]; static int nk; static size_t taken;
static void* take(uint32_t n) { const size_t z = (n + 16383) & ~16383ul; uint8_t* b = mmap(0, z + 16384, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0); mprotect(b + z, 16384, PROT_NONE); K[nk].base = b; K[nk].n = z + 16384; taken += n; return K[nk++].at = b + z - n; }
static void drop(void* p) { for (int i = 0; i < nk; i++) if (K[i].at == p) munmap(K[i].base, K[i].n), K[i].at = 0; }
static volatile int created, settled, ready, left; static int vehicle = -1, lot = 1; static uint64_t ha = 1469598103934665603ull, hl = 1469598103934665603ull; static int laps;
static void pads(rx_pad* p, int i) { memset(p, 0, 4 * sizeof *p); p[0].right_trigger = 200; p[0].lx = (int16_t)((i / 90 % 2 ? 1 : -1) * (9000 + i / 600 % 3 * 10000)); p[0].ly = (int16_t)(i / 70 % 3 * 20000 - 20000); p[0].rx = (int16_t)(i / 110 % 3 * 20000 - 20000); if (i % 1000 > 990) p[0].buttons |= 0x20; }
static void mix(uint64_t* h, const rx_bike_state* b) { const uint8_t* p = (const void*)b->position; for (unsigned i = 0; i < sizeof b->position + sizeof b->orientation; i++) *h = (*h ^ p[i]) * 1099511628211ull; }
static void wait_for(volatile int* v) { while (!*v) usleep(200); }
/* CELLS=<file>: a profile taken by both (tools/vehicles/own - <file>) */
#include "../compat/lot_pieces.h"
static void* cells; static int ncells; static int (*l_import)(struct rx_session*, const void*, uint32_t); static uint8_t* kept;
static void cells_read(void) { const char* p = getenv("CELLS"); FILE* f = p ? fopen(p, "rb") : NULL; if (!f) return; cells = malloc(4 << 20); ncells = fread(cells, 1, 4 << 20, f) / sizeof(rx_profile_cell); fclose(f); }
static int shared(int k) { if (k >= LOT_RUTS_FROM && k < LOT_RUTS_TO) return 0; for (unsigned r = 0; r < sizeof LOT_OWN / sizeof *LOT_OWN; r++) if (k >= LOT_OWN[r][0] && k < LOT_OWN[r][1]) return 0; return 1; }
static void* second(void* u) {
    struct rx_session* s = l_create(DATA_DIR "/game"); if (!s) { printf("FAIL lot create: %s\n", l_error(NULL)); exit(1); }
    wait_for(&created); const double t = now(); lot_facts f; if (!l_settle(&f)) { printf("FAIL settle\n"); exit(1); } printf("settled in %.0f ms: %.1f MB of its own in %d runs, %d pieces unlike\n", now() - t, f.bytes / 1048576.0, f.runs, f.unlike); settled = 1;
    if (ncells && l_import(s, cells, ncells)) { printf("FAIL lot profile\n"); exit(1); } if (vehicle >= 0) l_vehicle(s, vehicle < 1000 ? 4 : 0, vehicle); 
    if (l_drive(s, NULL)) { printf("FAIL lot: %s\n", l_error(s)); exit(1); } *l_trim = 21; *l_trim_early = 49; rx_camera cam; rx_bike_state b; int i = 0;
    for (; i < 400 && !(l_state(s) == RX_SESSION_RACING && !l_cam(s, &cam)); i++) if (l_step(s, 1 / 60.f)) { printf("FAIL lot start: %s\n", l_error(s)); exit(1); }
    for (i = 0; i < 1500 || (lot == 1 && !ready); i++) { rx_pad p[4]; pads(p, i); l_input(s, NULL, p, 1); if (l_step(s, 1 / 60.f)) { printf("FAIL lot step %d: %s\n", i, l_error(s)); exit(1); } if (i < 1500 && !l_bike(s, &b)) mix(&hl, &b); if (lot == 1 && !ready) usleep(100); }
    printf("lot ridden %d steps, at %.1f %.1f %.1f, stray %u\n", i, b.position[0][0], b.position[0][1], b.position[0][2], l_stray()); l_destroy(s); left = 1; return NULL;
}
int main(int c, char** v) {
    setenv("RX_JOB_THREADS", "0", 1); if (getenv("LOT")) lot = atoi(getenv("LOT")); if (c > 3) vehicle = atoi(v[3]); pthread_t th; pthread_attr_t at; pthread_attr_init(&at); pthread_attr_setstacksize(&at, 16 << 20);
    struct rx_session* s;
    if (lot) {
        void* d = dlopen(DATA_DIR "/../mac/lot.dylib", RTLD_NOW | RTLD_LOCAL); if (!d) { printf("FAIL %s\n", dlerror()); return 1; }
        #define GET(p, n) if (!(p = dlsym(d, n))) { printf("FAIL no %s\n", n); return 1; }
        GET(l_import, "rx_session_profile_import") GET(l_create, "rx_session_create") GET(l_destroy, "rx_session_destroy") GET(l_step, "rx_session_advance_dt") GET(l_state, "rx_session_get_state") GET(l_input, "rx_session_set_input") GET(l_bike, "rx_session_bike") GET(l_cam, "rx_session_camera") GET(l_vehicle, "rx_session_set_vehicle") GET(l_drive, "rx_session_test_drive_start") GET(l_error, "rx_session_last_error") GET(l_stray, "rx_vita_stray_bytes") GET(l_borrow, "lot_borrow") GET(l_settle, "lot_settle") GET(l_trim, "rx_trim") GET(l_trim_early, "rx_trim_early")
    }
    cells_read(); if (!rx_mem_init()) return 1; /* first: the lot starts up in its heap */
    if (lot) { l_borrow(rx_vita_range(RX_VITA_HEAP_LO + (160u << 20)), rx_vita_range, take, drop); pthread_create(&th, &at, second, NULL); }
    s = rx_session_create(DATA_DIR "/game"); if (!s) { printf("FAIL create %s\n", rx_session_last_error(NULL)); return 1; }     if (lot) { kept = malloc(LOT_TOP << 16); memcpy(kept, rx_vita_range(RX_VITA_HEAP_LO), LOT_TOP << 16); }
    created = 1; if (lot) wait_for(&settled); if (ncells && rx_session_profile_import(s, cells, ncells)) { printf("FAIL profile\n"); return 1; } if (vehicle >= 0) rx_session_set_vehicle(s, vehicle < 1000 ? 4 : 0, vehicle); rx_vita_spare = lot != 0; if (lot == 2) wait_for(&left);
    rx_event_spec e; rx_session_event_default(&e); snprintf(e.location, sizeof e.location, "%s", v[1]); snprintf(e.event_type, sizeof e.event_type, "%s", v[2]); e.riders = 1; rx_session_replay_begin_event(s, &R); if (rx_session_event_load(s, &e)) { printf("FAIL event: %s\n", rx_session_last_error(s)); return 1; }
    rx_trim = 21; rx_trim_early = 49; rx_camera cam; int i = 0; for (; i < 4000 && !(rx_session_get_state(s) == RX_SESSION_COUNTDOWN && !rx_session_camera(s, &cam)) && rx_session_get_state(s) != RX_SESSION_RACING; i++) if (confirm(s), rx_session_advance_dt(s, 1 / 60.f)) { printf("FAIL start: %s\n", rx_session_last_error(s)); return 1; }
    ready = 1; if (lot) wait_for(&left);
    if (lot) { int bad = 0; for (int k = 0; k < LOT_TOP; k++) if (shared(k) && memcmp(kept + (k << 16), rx_vita_range(RX_VITA_HEAP_LO) + (k << 16), 1 << 16)) { if (!bad++) printf("first changed piece %d\n", k); } printf(bad ? "FAIL %d shared pieces changed\n" : "%d shared pieces changed\n", bad); }
    for (; i < 6000 && rx_session_get_state(s) != RX_SESSION_RACING; i++) if (confirm(s), rx_session_advance_dt(s, 1 / 60.f)) { printf("FAIL start: %s\n", rx_session_last_error(s)); return 1; }
    rx_bike_state b; for (int k = 0; k < 900; k++) { rx_pad p[4]; pads(p, k); rx_session_set_input(s, NULL, p, 1); if (confirm(s), rx_session_advance_dt(s, 1 / 60.f)) { printf("FAIL step: %s\n", rx_session_last_error(s)); return 1; } if (!rx_session_bike(s, &b)) mix(&ha, &b); }
    printf("race %016llx after %d steps, stray %u\n", (unsigned long long)ha, i, rx_vita_stray_bytes()); if (lot) printf("ride %016llx\nlargest read not lent %u KB\n", (unsigned long long)hl, rx_vita_unlent >> 10); fflush(stdout); _exit(0);
}
