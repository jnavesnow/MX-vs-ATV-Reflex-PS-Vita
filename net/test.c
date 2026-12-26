/* test <server or -> <app id file or -> <host|join|look> <name> [seconds]: one player without the game; test.sh runs several against the stand-in server */
#include "photon.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <unistd.h>
static double t0, lat, latmax; static int got[PH_PLAYERS * 4], bad, nlat;
static double now(void) { struct timeval t; gettimeofday(&t, NULL); return t.tv_sec + t.tv_usec * 1e-6; }
static void say(const char* f, ...) { va_list a; va_start(a, f); printf("%6.2f ", now() - t0); vprintf(f, a); puts(""); va_end(a); fflush(stdout); }
typedef struct { int32_t n; double at; uint8_t fill[600]; } msg;
static void on(int from, int code, const uint8_t* d, int n) { msg m; if (n != sizeof m || code != 7 || from < 1 || from >= PH_PLAYERS * 4) { bad++; return; } memcpy(&m, d, n); if (m.n != got[from]) bad++; got[from] = m.n + 1; for (int i = 0; i < 600; i++) if (m.fill[i] != (uint8_t)(m.n * 7 + i)) { bad++; break; } const double l = now() - m.at; lat += l; nlat++; if (l > latmax) latmax = l; }
int main(int c, char** v) {
    t0 = now(); char id[64] = "00000000-0000-0000-0000-000000000000"; if (strcmp(v[2], "-")) { FILE* f = fopen(v[2], "r"); if (!f || fscanf(f, "%63s", id) != 1) return puts("no App ID"), 1; fclose(f); }
    ph.got = on; ph.log = say; ph_start(id, "reflex-test", v[4], getenv("REGION"), strcmp(v[1], "-") ? v[1] : NULL); int was = -1, asked = 0, sent = 0, most = 0; double next = 0; const double len = c > 5 ? atof(v[5]) : 10;
    while (now() - t0 < len && ph.state != PH_FAILED) {
        ph_update(); if (ph.state != was) say("state %d", was = ph.state); if (ph.nplayers > most) most = ph.nplayers;
        if (ph.state == PH_LOBBY && !asked && !strcmp(v[3], "host")) asked = 1, ph_host("test room", 4, 0);
        if (ph.state == PH_LOBBY && !asked && !strcmp(v[3], "join")) for (int i = 0; i < ph.nrooms; i++) if (!strcmp(ph.rooms[i].name, "test room")) { say("room %d/%d", ph.rooms[i].players, ph.rooms[i].max); asked = 1; ph_join("test room"); break; }
        if (ph.state == PH_ROOM && ph.nplayers > 1 && now() > next && sent < 60) { next = now() + 0.05; msg m; memset(&m, 0, sizeof m); m.n = sent++; m.at = now(); for (int i = 0; i < 600; i++) m.fill[i] = m.n * 7 + i; ph_send(7, &m, sizeof m); }
        usleep(2000);
    }
    printf("%s: end state %d %s; most players %d; sent %d; got", v[4], ph.state, ph.error, most, sent); for (int i = 1; i < PH_PLAYERS * 4; i++) if (got[i]) printf(" %d from %d", got[i], i); printf("; wrong %d; delay mean %.1f max %.1f ms; host %d me %d\n", bad, nlat ? lat / nlat * 1e3 : 0, latmax * 1e3, ph_host_id(), ph.me); ph_stop(); return 0;
}
