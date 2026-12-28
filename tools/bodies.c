/* bodies <vehicle id> <type>: a vehicle's collision body, and which of the five bodies are loaded with it (solid.py) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rx_api.h"
#include "rx_game.h"
#include "rx_solid.h"
#include "world.h"
#include "world_util.h"
#include "world_extern.h"
int rx_session_set_vehicle(struct rx_session*, int, int); int rx_session_solids(struct rx_session*, const rx_solid*, rx_solid*); extern rx_addr rx_solid_ours; rx_addr phys_body_record(rx_addr); int rx_database_vf_has_handle(rx_addr, rx_addr, uint32_t, uint32_t); extern int rx_trim, rx_trim_early;
int main(int c, char** v) {
    setenv("RX_JOB_THREADS", "0", 1); struct rx_session* s = rx_session_create(DATA_DIR "/game"); rx_event_spec ev; rx_session_event_default(&ev); ev.riders = 1; snprintf(ev.location, sizeof ev.location, "FR_Cheyenne"); snprintf(ev.event_type, sizeof ev.event_type, "FreeRide"); ev.vehicle_class = atoi(v[2]); rx_session_set_vehicle(s, 4, atoi(v[1]));
    if (rx_session_event_load(s, &ev)) return printf("load: %s\n", rx_session_last_error(s)), 1; for (int i = 0; i < 4000 && rx_session_get_state(s) != 2; i++) if (rx_session_advance_dt(s, 1 / 60.0f)) return printf("step: %s\n", rx_session_last_error(s)), 1; for (int i = 0; i < 60; i++) rx_session_advance_dt(s, 1 / 60.0f);
    static rx_solid none[3]; rx_session_solids(s, none, NULL); const rx_addr V = rx_solid_ours, A = phys_body_record(U32(V, 0x17c)), shape = U32(A, 0x2c);
    const rx_addr f = rx_sp() - 0x400 & ~15u, sp = rx_sp(); rx_set_sp(f - 0x100); memset(rx_host(f), 0, 0x40); SF32(f, 0x1c, 1); WORLD_CTX(U32(U32(shape, 0), 0xc), &WCTX(.ecx = shape), 0, f, f + 0x10, f + 0x20, f + 0x30); rx_set_sp(sp);
    printf("vehicle %s type %s: mass %.3f inertia %.3f %.3f %.3f, %d children, box %.2f %.2f %.2f to %.2f %.2f %.2f; material %08x %08x; loaded:", v[1], v[2], F32(A, 0), F32(A, 0x10), F32(A, 0x14), F32(A, 0x18), (int)(U32(shape, 0x30) - U32(shape, 0x2c)) >> 2, F32(f, 0x20), F32(f, 0x24), F32(f, 0x28), F32(f, 0x30), F32(f, 0x34), F32(f, 0x38), U32(A, 0x20), U32(A, 0x24));
    static const char* names[] = {"Ron_BikeCollisionExperiment", "RonR_ATVProxyCollision", "UTVProxyCollision", "BuggyProxyCollision", "TrophyTruckProxyCollision"}; for (int i = 0; i < 5; i++) { strcpy(rx_host(f), names[i]); const rx_addr was = rx_sp(); rx_set_sp(f - 0x100); printf(" %d", rx_database_vf_has_handle(U32(U32(0, 0x00a95844), 8), f, 0x6c6c6f63u, 0x7369u)); rx_set_sp(was); } puts("");
    printf("composite %08x:", U32(shape, 0)); for (int j = 4; j < 0xb0; j += 4) printf(" %x", U32(shape, j)); puts(""); const int n = (U32(shape, 0x30) - U32(shape, 0x2c)) >> 2;
    for (int i = 0; i < n; i++) { const rx_addr k = U32(U32(shape, 0x2c), 4 * i); printf("  child %08x:", U32(k, 0)); for (int j = 4; j < 0x20; j += 4) printf(" %x", U32(k, j)); printf(" |"); for (int j = 0x20; j < 0x70; j += 4) printf(" %.3g", F32(k, j)); printf(" | turn"); for (int j = 0; j < 4; j++) printf(" %.3f", F32(U32(shape, 0x44), 16 * i + 4 * j)); printf(" at"); for (int j = 0; j < 4; j++) printf(" %.3f", F32(U32(shape, 0x5c), 16 * i + 4 * j)); printf(" /"); for (int j = 0; j < 4; j++) printf(" %.3f", F32(U32(shape, 0x74), 16 * i + 4 * j)); puts(""); } return 0;
}
