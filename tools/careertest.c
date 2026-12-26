/* careertest: a new player with the locks on wins every career series that can be raced, again and again, until nothing more opens; prints what stays shut */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "rx_api.h"
#include "events.h"
#include "fmt_db.h"
#include <stdarg.h>
void say(const char* f, ...) { va_list a; va_start(a, f); vfprintf(stderr, f, a); va_end(a); fputc(10, stderr); }
int main(int c, char** v) {
    fmt_install* in = fmt_install_open(DATA_DIR "/game"); if (!in || !events_load(in)) return 1;
    const char* path = v[1]; unlink(path); events_unlock(c > 2); events_profile(path);
    static gar_series g[48], s[32]; ev_rewards w; int won[1024] = {0}, more = 1, round = 0, races = 0; const int before = events_balance();
    while (more) {
        more = 0; round++; const int ng = events_career_groups(g, 48); int open = 0; for (int i = 0; i < ng; i++) open += !g[i].locked; printf("round %d: %d of %d groups open, %d credits\n", round, open, ng, events_balance());
        for (int i = 0; i < ng; i++) { if (g[i].locked) continue; const int n = events_career_series(g[i].product, s, 32); for (int k = 0; k < n; k++) { ev_choice e; const int ok = events_career_choice(s[k].id, &e, NULL); if (s[k].locked || won[s[k].id]) continue; if (!ok) continue; if (!s[k].fits && !getenv("ANY")) continue; won[s[k].id] = 1; more = 1; races++; if (!events_career_settle(s[k].id, 0, &w)) printf("  %d not settled\n", s[k].id); printf("  series %d %s %s/%s/%d laps %d format %d class %d rivals c%d: %d + %d, opens", s[k].id, s[k].key ? s[k].key : "?", e.activity, e.level, e.track_id, e.duration, e.format, e.vehicle_class, e.ai_class, w.prize, w.bonus); for (int q = 0; q < w.n; q++) printf(" %s", w.key[q]); printf("\n"); } }
    }
    const int ng = events_career_groups(g, 48); printf("left after %d races, %d credits more:\n", races, events_balance() - before); for (int i = 0; i < ng; i++) { const int n = events_career_series(g[i].product, s, 32); printf(" %s%s:", g[i].key ? g[i].key : "?", g[i].locked ? " LOCKED" : ""); for (int k = 0; k < n; k++) if (!won[s[k].id]) { ev_choice e; printf(" %d(%s%s%s %s)", s[k].id, s[k].locked ? "locked " : "", s[k].fits ? "" : "other vehicle ", events_career_choice(s[k].id, &e, NULL) ? "" : "not built", s[k].format_key + 4); } printf("\n"); }
    return 0;
}
