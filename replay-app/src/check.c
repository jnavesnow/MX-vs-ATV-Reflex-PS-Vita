/* check <game> <file.rpl> [others]: does this computer's core ride the replay as the Vita did? */
#include <stdio.h>
#include <stdlib.h>
#include "rpl.h"
int main(int c, char** v) {
    static rpl r; if (c < 3) return 2; if (rpl_read(&r, v[2])) return fprintf(stderr, "%s\n", r.error), 1; const ev_choice* e = &r.choice.ev;
    printf("%s/%s/%d class %d series %d format %d skill %d duration %d riders %d notes %u cells %d vehicle %d %d\n", e->activity, e->level, e->track_id, e->vehicle_class, e->series, e->format, e->ai_skill, e->duration, r.h.riders, r.h.notes, r.choice.ncells, e->vehicle_owner, e->vehicle_id);
    if (rpl_start(&r, v[1], c > 3 ? atoi(v[3]) : 0)) return fprintf(stderr, "%s\n", r.error), 1; int k; while ((k = rpl_step(&r)) > 0) ; if (k < 0) return fprintf(stderr, "%s\n", r.error), 1;
    printf("%u of %u steps, %.1f s, state %d: %u places compared, %u differ", r.step, r.h.steps, r.time, rx_session_get_state(r.s), r.checks, r.wrong); if (r.wrong) printf(", first at step %u, at most %.4f ft", r.first_wrong, r.worst); printf("\n"); return r.wrong != 0;
}
