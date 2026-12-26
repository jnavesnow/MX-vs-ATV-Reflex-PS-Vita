/* The mini games' referee (Tag, Snake, Infection): one Vita decides for all (the lowest gate still there), by the original's rules (race_tag.c, race_snake.c,
 * race_infection.c). Every Vita's own core rides only its own player; it tells the referee about them, and follows what the referee says. No core and no network in here. */
#pragma once
#include <stdint.h>
#define PARTY_RIDERS 4
#define PARTY_NOBODY 255
enum { PARTY_NONE, PARTY_TAG, PARTY_SNAKE, PARTY_INFECTION };
enum { PARTY_WRECKED = 1, PARTY_OUT = 2 }; /* OUT: Snake, cut off; Infection, too long out of bounds */
/* what each says about itself. done: how many rounds it has seen end; killer: whose trail it hit; reach: how far off it takes the ball, squared; push: what the ball gets when it lets go */
typedef struct __attribute__((packed)) { uint8_t playing, done, flags, killer; float at[3], reach, push[3]; } party_me;
typedef struct __attribute__((packed)) { float time, total; uint8_t wins, count; } party_row; /* time: with the ball in this round; count: cut off or infected by them, all rounds */
typedef struct __attribute__((packed)) {
    uint8_t mode, target, ended, over, winner; /* ended: rounds so far, the last one won by winner; over: that was the match */
    uint8_t holder, drops, out, there, first, healthy; /* out: bits, cut off or infected; first: who begins the next round infected; healthy: the last one seen so */
    uint8_t ball_by, judged; /* who runs the loose ball; the round (from 1) that has begun */
    float ball[3], drop_at[3], drop_push[3], lock[PARTY_RIDERS]; party_row row[PARTY_RIDERS];
} party_state;
typedef struct { int here; party_me me; float from[3]; } party_in; /* from: where it was in the message before */
#define TAG_ROUND 60.0f
void party_begin(party_state* s, int mode, int target);
/* a moment: `self` is this Vita's gate; ball: where our own core has the loose ball */
void party_step(party_state* s, const party_in in[PARTY_RIDERS], int self, const float ball[3], float dt);
int party_sane(const party_state* s, int mode); /* what came from outside can be used */
int party_order(const party_state* s, uint8_t out[PARTY_RIDERS]); /* gates, the best first, those who are there; how many */
