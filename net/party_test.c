/* whole matches of the three mini games among made-up riders, who are 0 to 0.2 s late: net/party_test.sh */
#include "party.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static float rnd(void) { return rand() / (float)RAND_MAX; }
static int match(int mode, int players, int target, int leaves) {
    party_state s; party_begin(&s, mode, target); party_in in[4]; memset(in, 0, sizeof in); float at[4][3], timer[4], ball[3] = {0, 0, 0}, wreck[4] = {0}, t = 0; int grabs = 0, drops = 0, ends = 0, was_end = 0, holder = PARTY_NOBODY, gone = -1, self = 0;
    for (int i = 0; i < 4; i++) { at[i][0] = 24 * cosf(i * 1.57f); at[i][1] = 0; at[i][2] = 24 * sinf(i * 1.57f); timer[i] = 6; }
    for (int k = 0; k < 60 * 3600; k++, t += 1 / 60.0f) {
        for (int i = 0; i < players; i++) {
            party_in* p = &in[i]; if (i == gone) { p->here = 0; continue; } p->here = 1;
            if (p->me.done != s.ended && p->me.playing && rnd() < 0.2f) p->me.playing = 0, p->me.flags = 0, timer[i] = 9;
            if (!p->me.playing) { if ((timer[i] -= 1 / 60.0f) <= 0 && !s.over) p->me.playing = 1, p->me.done = s.ended, wreck[i] = 0, at[i][0] = 24 * cosf(i * 1.57f), at[i][2] = 24 * sinf(i * 1.57f), memcpy(p->me.at, at[i], 12), memcpy(p->from, at[i], 12); continue; }
            const float* to = mode == PARTY_TAG ? (s.holder == PARTY_NOBODY ? ball : at[s.holder]) : at[(i + 1) % players]; float d[3], l = 0; for (int j = 0; j < 3; j++) d[j] = to[j] - at[i][j], l += d[j] * d[j]; l = sqrtf(l) + 1e-3f; if (s.holder == i) d[0] = 1, d[1] = 0, d[2] = 0.3f, l = 1;
            for (int j = 0; j < 3 && !wreck[i]; j++) at[i][j] += d[j] / l * (40 + 10 * i) / 60; if (wreck[i] > 0 && (wreck[i] -= 1 / 60.0f) < 0) wreck[i] = 0; if (mode == PARTY_TAG && !wreck[i] && rnd() < 0.0012f) wreck[i] = 3;
            if (mode == PARTY_SNAKE && rnd() < 0.002f) p->me.flags = PARTY_OUT, p->me.killer = (i + 1) % players; if (mode == PARTY_INFECTION && rnd() < 0.0003f) p->me.flags = PARTY_OUT;
            if (mode == PARTY_TAG) p->me.flags = wreck[i] ? PARTY_WRECKED : 0; if (k % 6 == i || i == self) memcpy(p->from, p->me.at, 12), memcpy(p->me.at, at[i], 12); p->me.reach = 100; p->me.push[0] = 1000;
        }
        if (leaves && t > 100 && gone < 0) gone = leaves == 2 ? 0 : players - 1, self = gone == 0 ? 1 : 0;
        const uint8_t d0 = s.drops; party_step(&s, in, self, ball, 1 / 60.0f); if (s.drops != d0) drops++, memcpy(ball, s.drop_at, 12), ball[1] = 0, ball[0] += 20; if (s.holder != holder && s.holder != PARTY_NOBODY) grabs++; holder = s.holder; if (!party_sane(&s, mode)) return printf("  not sane\n"), 1;
        if (s.ended != was_end) { was_end = s.ended; ends++; ball[0] = ball[2] = 0; } if (s.over) break;
    }
    uint8_t o[4]; const int n = party_order(&s, o); int wins = 0; for (int i = 0; i < 4; i++) wins += s.row[i].wins; printf("  mode %d, %d players, to %d%s: %d rounds in %.0f s, over %d, won by %d; order", mode, players, target, leaves == 2 ? ", the referee leaves" : leaves ? ", one leaves" : "", s.ended, t, s.over, s.winner); for (int i = 0; i < n; i++) printf(" %d(%d, %.0f s, %d)", o[i], s.row[o[i]].wins, s.row[o[i]].total, s.row[o[i]].count); printf("; %d grabs %d drops\n", grabs, drops);
    const int w = !s.over || s.winner != o[0] || s.row[s.winner].wins != target || (!leaves && (mode == PARTY_INFECTION ? wins > s.ended : wins != s.ended)) || ends != s.ended || (mode == PARTY_TAG && !grabs); if (w) puts("    ^ wrong"); return w;
}
int main(void) { int bad = 0; for (int m = 1; m < 4; m++) for (int p = 2; p < 5; p++) for (int l = 0; l < 3; l++) for (int t = 1; t < 5; t += 3) bad += match(m, p, t, l); printf(bad ? "%d WRONG\n" : "referee: all matches right\n", bad); return bad != 0; }
