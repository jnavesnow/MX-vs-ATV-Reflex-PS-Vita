/* the mini games of multiplayer: what the core is told about the others, and what it says of its own rider (party.py puts it to use; app/party.inc fills it) */
#pragma once
#include <stdint.h>
typedef struct {
    int mode, others; /* 0 off, 1 Tag, 2 Snake, 3 Infection; riders who are not in the core */
    int end, won, over; /* the referee has ended the round: we won it, it was the match */
    int raise; /* 1 we took the ball, 2 we lost it; 4, 8 another did; 16 another was infected or cut off */
    /* Tag */ int holder, run, place; /* 0 nobody, 1 we, 2 another; the ball is ours to run; put it at `ball` with `push` */ float left, ball[3], push[3]; /* left: seconds the holder still needs */
    int dropped; float gave[3]; /* from the core: we lost it, with this push */
    /* Infection */ int sick, first; /* we are, by the referee; we begin the round so */
    /* Snake */ int slot, killer; /* our gate, by which the trails are coloured; from the core: whose trail cut us off, -1 */ struct { int on, wide; float at[3], up[3]; } snake[4]; /* where the others lay theirs */
} rx_vita_party_t;
extern rx_vita_party_t rx_party;
typedef struct { int state, wrecked, outside; float at[3], reach, ball[3], energy, bounds, radius, centre[3], half; } rx_vita_party_state; /* bounds: seconds left to come back, 0 inside; centre: of the wall, half: of its height */
/* the trails as triangles, kept in step with the core's own segments: four corners each, in a ring */
#define TRAIL_ROOM 2048
typedef struct { float p[3], uv[2]; uint32_t c; } rx_vita_corner;
typedef struct { rx_vita_corner* v; volatile uint32_t head, tail; uint8_t first[TRAIL_ROOM]; float at[TRAIL_ROOM][3]; uint32_t colour; } rx_vita_trail;
extern rx_vita_trail rx_vita_trails[4];
