/* between a core and the referee, after every step: used by the race (app/party.inc) and by the test on the Mac (tools/party.c) */
#pragma once
#include "party.h"
#include "rx_vita_party.h"
#include <string.h>
struct rx_session; void rx_vita_party_step(struct rx_session* s); int rx_vita_party_read(struct rx_session* s, rx_vita_party_state* o);
typedef struct { party_state s; int slot, referee, latch, drops, holder, wound; uint8_t done, next; float push[3]; rx_vita_party_state c; } party_ride; /* done: rounds our core has seen end; latch: we lost the ball and the referee does not know yet */
static party_ride R_;
static int party_kind(const char* a) { return !strcmp(a, "Tag") ? PARTY_TAG : !strcmp(a, "Snake") ? PARTY_SNAKE : !strcmp(a, "Infection") ? PARTY_INFECTION : PARTY_NONE; }
static void party_ride_begin(int mode, int slot, int players) { memset(&R_, 0, sizeof R_); R_.slot = slot; R_.holder = PARTY_NOBODY; R_.s.holder = R_.s.winner = PARTY_NOBODY; memset(&rx_party, 0, sizeof rx_party); rx_party.mode = mode; rx_party.others = players - 1; rx_party.left = 1e9f; rx_party.slot = slot; rx_party.killer = -1; rx_party.first = !slot; }
/* the round that is judged is the one our core is in */
static int party_live(void) { return R_.c.state == 2 && R_.s.judged == (uint8_t)(R_.done + 1) && R_.s.ended == R_.done; }
static void party_ride_step(struct rx_session* core, float dt, int (*step)(const party_me*, const float*, float, party_state*)) {
    party_ride* r = &R_; const int was = r->c.state; if (!rx_vita_party_read(core, &r->c)) return; const rx_vita_party_state* c = &r->c;
    if (was == 2 && c->state == 3) r->done = r->next, r->latch = 0;
    if (rx_party.dropped) rx_party.dropped = 0, r->latch = 1, memcpy(r->push, rx_party.gave, 12);
    party_me me; memset(&me, 0, sizeof me); me.playing = c->state == 2; me.done = r->done; me.flags = (c->wrecked || (r->latch && r->s.mode == PARTY_TAG) ? PARTY_WRECKED : 0) | (c->outside ? PARTY_OUT : 0); me.killer = r->s.mode == PARTY_SNAKE && c->outside && rx_party.killer >= 0 && rx_party.killer < PARTY_RIDERS ? rx_party.killer : PARTY_NOBODY; memcpy(me.at, c->at, 12); me.reach = c->reach; memcpy(me.push, r->push, 12);
    r->referee = step(&me, c->ball, dt, &r->s); const party_state* s = &r->s; const int live = party_live();
    if (c->state == 2 && s->ended != r->done && !rx_party.end) r->next = s->ended, rx_party.won = s->winner == r->slot, rx_party.over = s->over, rx_party.end = 1;
    if (r->s.mode != PARTY_TAG) {
        const int out = live ? s->out : 0, me_ = 1 << r->slot; if (live && r->latch && (out & ~r->wound & ~me_)) rx_party.raise |= 16; r->wound = out; r->latch = live; /* the first of a round is nobody's news */
        rx_party.sick = live && r->s.mode == PARTY_INFECTION && (out & me_); rx_party.first = s->first == r->slot;
        for (int k = 0; k < PARTY_RIDERS; k++) rx_party.snake[k].on = live && k != r->slot && (s->there >> k & 1) && !(out >> k & 1);
    } else {
        const int h = live ? s->holder : PARTY_NOBODY; if (live && h != r->holder) { if (r->holder != PARTY_NOBODY) rx_party.raise |= r->holder == r->slot ? 2 : 8; if (h != PARTY_NOBODY) rx_party.raise |= h == r->slot ? 1 : 4; } r->holder = h;
        const int ours = r->latch; if (h != r->slot) r->latch = 0; rx_party.holder = h == PARTY_NOBODY ? 0 : h == r->slot ? !r->latch : 2; rx_party.run = !live || r->latch || (r->referee && h == PARTY_NOBODY); rx_party.left = h == PARTY_NOBODY ? 1e9f : TAG_ROUND - s->row[h].time;
        if (s->drops != r->drops) { r->drops = s->drops; if (r->referee && !ours && live) rx_party.place = 1; } memcpy(rx_party.ball, s->ball, 12); if (rx_party.place) memcpy(rx_party.ball, s->drop_at, 12), memcpy(rx_party.push, s->drop_push, 12);
        else if (live && !rx_party.run) for (int j = 0; j < 3; j++) { const float d = s->ball[j] - c->ball[j]; rx_party.ball[j] = d * d > 900 ? s->ball[j] : c->ball[j] + d * 0.25f; } /* ten positions a second, smoothed */
    }
}
