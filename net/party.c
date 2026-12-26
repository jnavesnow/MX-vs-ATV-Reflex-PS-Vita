/* see party.h */
#include "party.h"
#include <string.h>
static int there(const party_state* s) { int n = 0; for (int i = 0; i < PARTY_RIDERS; i++) n += s->there >> i & 1; return n; }
void party_begin(party_state* s, int mode, int target) { memset(s, 0, sizeof *s); s->mode = mode; s->target = target; s->winner = s->holder = s->healthy = PARTY_NOBODY; }
static void begin_next(party_state* s) { /* whose turn it is to start infected: the round's number over the riders who are there */
    int n = there(s); if (!n) return; n = s->ended % n; for (int i = 0; i < PARTY_RIDERS; i++) if (s->there >> i & 1 && !n--) { s->first = i; return; }
}
/* the round is over: the original counts it for the winner, and the match is over once somebody has enough of them */
static void end_round(party_state* s, int winner) {
    int best = winner; if (winner != PARTY_NOBODY) s->row[winner].wins++;
    for (int i = 0; i < PARTY_RIDERS; i++) { s->row[i].total += s->row[i].time; if (s->there >> i & 1 && (best == PARTY_NOBODY || s->row[i].wins > s->row[best].wins)) best = i; }
    s->winner = winner; if (best != PARTY_NOBODY && s->row[best].wins >= s->target) s->winner = best, s->over = 1;
    s->holder = PARTY_NOBODY; s->ended++; begin_next(s);
}
static float near2(const party_in* p, const float b[3]) { /* the ball from the way it came since its last message */
    float d[3], w[3], dd = 0, dw = 0; for (int j = 0; j < 3; j++) d[j] = p->me.at[j] - p->from[j], w[j] = b[j] - p->from[j], dd += d[j] * d[j], dw += d[j] * w[j];
    float t = dd > 1e-6f ? dw / dd : 1, o = 0; if (dd > 60 * 60) t = 1; /* put somewhere else */ t = t < 0 ? 0 : t > 1 ? 1 : t; for (int j = 0; j < 3; j++) { const float v = w[j] - d[j] * t; o += v * v; } return o;
}
static void drop(party_state* s, const party_in* p, int pushed) {
    s->lock[s->holder] = 5; for (int j = 0; j < 3; j++) s->drop_at[j] = s->ball[j] = p->me.at[j] + (j == 1 ? 7 : 0), s->drop_push[j] = pushed ? p->me.push[j] : 0; s->holder = PARTY_NOBODY; s->drops++;
}
void party_step(party_state* s, const party_in in[PARTY_RIDERS], int self, const float ball[3], float dt) {
    s->ball_by = self; const int was = s->there; s->there = 0; for (int i = 0; i < PARTY_RIDERS; i++) if (in[i].here) s->there |= 1 << i;
    if (s->there != was) begin_next(s);
    if (s->over || !in[self].me.playing || in[self].me.done != s->ended) return; /* between rounds */
    #define ON(i) (in[i].here && in[i].me.playing && in[i].me.done == s->ended)
    int n = there(s); if (n < 2) { s->row[self].wins = s->target - 1; end_round(s, self); return; } /* everyone else has gone */
    if (s->judged != (uint8_t)(s->ended + 1)) { s->judged = s->ended + 1; for (int i = 0; i < PARTY_RIDERS; i++) s->row[i].time = s->lock[i] = 0; s->healthy = PARTY_NOBODY; s->out = s->mode == PARTY_INFECTION ? 1 << s->first : 0; }
    if (s->mode == PARTY_TAG) {
        for (int i = 0; i < PARTY_RIDERS; i++) s->lock[i] = s->lock[i] > dt ? s->lock[i] - dt : 0;
        const int h = s->holder; if (h != PARTY_NOBODY) {
            if (!in[h].here || in[h].me.flags & PARTY_WRECKED) { drop(s, &in[h], in[h].here); return; }
            memcpy(s->ball, in[h].me.at, 12); s->ball[1] += 5; if ((s->row[h].time += dt) >= TAG_ROUND) { s->row[h].time = TAG_ROUND; end_round(s, h); } return;
        }
        memcpy(s->ball, ball, 12); int who = PARTY_NOBODY; float least = 1e30f; for (int i = 0; i < PARTY_RIDERS; i++) if (ON(i) && s->lock[i] <= 0 && !(in[i].me.flags & PARTY_WRECKED)) { const float d = near2(&in[i], ball); if (d < in[i].me.reach && d < least) least = d, who = i; }
        s->holder = who; return;
    }
    if (s->mode == PARTY_INFECTION) {
        const int sick = s->out; for (int i = 0; i < PARTY_RIDERS; i++) if (ON(i) && !(s->out >> i & 1)) {
            if (in[i].me.flags & PARTY_OUT) { s->out |= 1 << i; continue; }
            for (int k = 0; k < PARTY_RIDERS; k++) if (ON(k) && sick >> k & 1) { float d = 0; for (int j = 0; j < 3; j++) { const float v = in[i].me.at[j] - in[k].me.at[j]; d += v * v; } if (d < 144) { s->out |= 1 << i; s->row[k].count++; break; } }
        }
    } else for (int i = 0; i < PARTY_RIDERS; i++) if (ON(i) && in[i].me.flags & PARTY_OUT && !(s->out >> i & 1)) { s->out |= 1 << i; const int k = in[i].me.killer; if (k < PARTY_RIDERS && k != i) s->row[k].count++; }
    int left = 0; for (int i = 0; i < PARTY_RIDERS; i++) if (in[i].here && !(s->out >> i & 1)) left++, s->healthy = i; if (left <= 1) end_round(s, s->healthy);
}
int party_sane(const party_state* s, int mode) {
    #define FINE(v, m) ((v) > -(m) && (v) < (m))
    if (s->mode != mode || (s->holder >= PARTY_RIDERS && s->holder != PARTY_NOBODY) || (s->winner >= PARTY_RIDERS && s->winner != PARTY_NOBODY) || s->first >= PARTY_RIDERS || s->ball_by >= PARTY_RIDERS) return 0;
    for (int j = 0; j < 3; j++) if (!FINE(s->ball[j], 1e5f) || !FINE(s->drop_at[j], 1e5f) || !FINE(s->drop_push[j], 1e6f)) return 0;
    for (int i = 0; i < PARTY_RIDERS; i++) if (!FINE(s->row[i].time, 1e5f) || !FINE(s->row[i].total, 1e6f) || !FINE(s->lock[i], 100)) return 0; return 1;
}
int party_order(const party_state* s, uint8_t o[PARTY_RIDERS]) {
    int n = 0; for (int i = 0; i < PARTY_RIDERS; i++) if (s->there >> i & 1) o[n++] = i;
    for (int i = 1; i < n; i++) for (int j = i; j; j--) { const int a = o[j - 1], b = o[j]; const party_row *x = &s->row[a], *y = &s->row[b]; const float tx = x->total + (s->over ? 0 : x->time), ty = y->total + (s->over ? 0 : y->time); if (y->wins < x->wins || (y->wins == x->wins && (s->mode != PARTY_TAG || ty <= tx))) break; o[j] = a; o[j - 1] = b; }
    return n;
}
