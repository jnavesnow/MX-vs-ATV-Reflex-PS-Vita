/* a saved race read back (app/replay.h describes the file), and the core taken through it step by step */
#pragma once
#include <stdint.h>
#include "rx_api.h"
#include "../../app/pack.h"
#include "../../ui/events.h"
#include "../../app/replay.h"
#define CHOICE_MAGIC 0x35484352u
/* as in app/shared.h, which needs the Vita's headers */
typedef struct { uint32_t magic, go; ev_choice ev; body_choice look; int32_t model, nparts, part[32]; char title[64], place[64]; int32_t ncells; char poster[3][64], duration[64]; } choice_file;
enum { RP_DT = 1, RP_PAD = 2, RP_SKIP = 4, RP_BUMP = 8, RP_LEFT = 16, RP_CAMERA = 32, RP_CHECK = 64 };
typedef struct { uint32_t tick; int32_t rider, down; float fall[3], push[2]; } rp_note;
typedef struct {
    replay_head h; choice_file choice; const rx_profile_cell* cells; const rp_note* note; const uint8_t* in; uint8_t* all; uint32_t at;
    uint32_t step, checks, wrong, first_wrong; float worst; double time; /* what has been played */
    rx_pad pad; float dt; struct rx_session* s; uint64_t host; char error[200];
} rpl;
int rpl_read(rpl* r, const char* path);                   /* 0, or 1 with error set */
int rpl_start(rpl* r, const char* game, int others);      /* until the event stands ready, as game() in app/main.c does. others: rivals who are not in the core */
int rpl_step(rpl* r);                                     /* 1 played, 0 that was all, -1 error */
