/* Multiplayer: a session (the room friends find in the list), then a race (a hidden room of its own, as the race is a new process).
 * One thread talks to Photon (photon.c); everything here may be called from any thread and never waits for the network.
 * Riders are positions only, as the recorded ones are: every Vita rides its own bike, and shows the others where they say they are. */
#pragma once
#include "photon.h"
#include "../app/pack.h"
#include "party.h"
#include "rx_solid.h"
#define NET_RIDERS 4
typedef struct { int32_t type, location, track, duration, vehicle_class; } net_event; /* the game's own ids: each looks them up in its own tables */
typedef struct { int32_t model, n, part[32]; } net_parts; /* what a vehicle is made of: the others may not know it by its key */
typedef struct { int id, ready; char name[32]; } net_player;
typedef struct { int state, me, host, n, nrooms, has_event, begun; char error[96], room[48], meet[16]; /* meet: only those with the same one see each other: the region, and four signs made from the App ID and the version */ net_player who[NET_RIDERS]; ph_room rooms[PH_ROOMS]; net_event ev; } net_view;
/* dir: where the App ID (appid.txt) and online.txt (name; photon_region for tests) are; other_id: a second place to look for the App ID, or NULL */
int net_start(const char* dir, const char* other_id, const char* server, void (*log)(const char* f, ...)); /* 0: no App ID */
void net_look(net_view* v);
void net_host(const net_event* e); void net_join(const char* room); void net_leave(void); void net_ready(int on); void net_begin(void);
void net_stop(void); /* waits for the thread */
/* ---- the race: net_view.begun leaves race.net in dir for the race's process ---- */
int net_slot(void);     /* which gate is ours: 0 the host's, then as they came */
int net_race(const char* dir, const char* other_id, const char* server, const body_choice* look, const net_parts* parts, const uint8_t* nodes[2], const int n[2], void (*log)(const char* f, ...)); /* 0: not a multiplayer race; how many race otherwise */
const char* net_name(void);
void net_loaded(void);  /* ours stands at the gate */
enum { NET_WAIT, NET_GO, NET_ALONE };
/* before that, on the practice lot: */ void net_lot_loaded(void); int net_lot(void); /* 0 someone is still loading, 1 everyone can begin, 2 someone has begun: go to the gate */ void net_lot_begin(void);
void net_lot_state(const float (*bike)[16], const float (*rider)[16]); /* ours on the practice lot, 10 times a second; and theirs there, as net_between: */
int net_go(void);       /* everyone does: go; ALONE: nobody came, or the connection was lost */
typedef struct { int id, slot, gone, nb, nr, laps, along; uint32_t finish; float best; body_choice look; char name[32]; uint8_t node[2][96]; net_parts parts; } net_rider;
int net_rider_at(int i, net_rider* r); /* i < NET_RIDERS - 1; 0: not known yet */
/* where rider i is now: two moments of theirs and how far between them (above 1: a little beyond the last one). 0: nothing recent */
typedef struct { float at[2][3]; int16_t q[7 * 192]; float clock; } net_pose;
void net_wake(void); /* the Vita's network, once */
int net_between(int i, net_pose* a, net_pose* b, float* t); int net_lot_between(int i, net_pose* a, net_pose* b, float* t);
void net_state(int laps, int along, const float (*bike)[16], const float (*rider)[16]); /* ours, 10 times a second */
/* contact: who notices one tells the other, whose picture of it is a quarter of a second different (i as in net_rider_at) */
void net_hit(int i, const float d[6]); int net_was_hit(int i, float d[6]); /* what it gave them: velocity, and spin about their own axes */
void net_body(rx_solid_body* b, const float body[13], const float picture[16]); /* body: rx_session_body's, picture: bone 0 of the bike's pose, the same moment */ int net_body_of(int i, rx_solid_body* b); /* what our vehicle's body is made of, once; and theirs, once they have said */
void net_solid(int on); /* ours: not while we lie on the ground */
/* where the middle of rider i's vehicle is now (as net_between), how it is turned (x y z w), its velocity and its spin about its own axes, a second; 0: nowhere, or nothing to run into */
int net_at(int i, int in_lot, float at[3], float turn[4], float vel[3], float spin[3]);
void net_on_lot(int on); /* contact on the practice lot, or no longer: what is under way is forgotten */
void net_finish(uint32_t ticks, float best);
/* the mini games: party.h. Once a step: what our own core says of us (ball: where it has the loose one), and what holds for everyone; 1 while we are the referee */
void net_party(int mode, int target); int net_party_step(const party_me* me, const float ball[3], float dt, party_state* out);
void net_party_look(party_state* out); /* any thread */
