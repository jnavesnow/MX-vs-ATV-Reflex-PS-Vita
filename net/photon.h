/* A small Photon Cloud (PUN "classic") client over TCP, for rooms and messages between Vitas: name server -> master of the region (list, host, join) -> game server.
 * One thread owns it: call ph_update often (it sends, receives, moves on); asking for an address blocks it for up to seconds, so not the drawing thread; nothing else waits. */
#pragma once
#include <stdint.h>
enum { PH_OFF, PH_LOGIN, PH_LOBBY, PH_ENTERING, PH_ROOM, PH_FAILED };
#define PH_ROOMS 32
#define PH_PLAYERS 8
#define PH_MAX 3000 /* bytes in a message: a truck and its rider are over 1024 (ph_client.out has room for 4096) */
#define PH_REGION "usw" /* unless told another; 85 ms from the user (us 140, eu 254). Everyone has to be in the same one to meet, so it is not chosen by speed (Vita3K and a real Vita came out with different ones) */
typedef struct { char name[48]; int players, max, open; } ph_room;
typedef struct { int id; char name[32]; } ph_player;
typedef struct {
    int state, me, nrooms, nplayers, refused; /* refused: by Photon itself, trying again is no use */ char error[96], region[16], room[48]; ph_room rooms[PH_ROOMS]; ph_player players[PH_PLAYERS]; /* players: us too; the lowest id is the host */
    void (*got)(int from, int code, const uint8_t* data, int n); /* a message (code 1..199) */
    void (*log)(const char* f, ...);
} ph_client;
extern ph_client ph;
/* server: NULL for Photon's own; region: NULL or "" for PH_REGION */
void ph_start(const char* app_id, const char* version, const char* name, const char* region, const char* server);
void ph_host(const char* room, int max, int hidden); /* hidden: not in anyone's list; joined by its name */
void ph_join(const char* room);
void ph_close_room(void); /* the race starts: nobody else comes in */
void ph_leave(void);      /* back to the lobby */
void ph_send(int code, const void* data, int n);
void ph_update(void);
void ph_stop(void);
int ph_waiting(void); /* bytes that could not go out yet */
void ph_hurry(void); /* any thread: ph_stop is coming, don't wait for an address */
static inline int ph_host_id(void) { int h = 0; for (int i = 0; i < ph.nplayers; i++) if (!h || ph.players[i].id < h) h = ph.players[i].id; return h; }
